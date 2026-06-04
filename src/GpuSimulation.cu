#include "GpuSimulation.hpp"

#include <cuda_runtime.h>

// Thrust is CUDA's built-in library of parallel algorithms (sort, scan, ...).
// We use it to sort particles by their grid cell -- the parallel equivalent of
// std::sort, but running on the GPU.
#include <thrust/device_ptr.h>
#include <thrust/execution_policy.h>
#include <thrust/sort.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Error checking helper.
//
// CUDA calls return an error code instead of throwing. This macro wraps a call,
// checks the code, and aborts with a clear message if something went wrong.
// `do { ... } while (0)` is a C/C++ idiom that lets a multi-statement macro be
// used like a single statement (with a trailing semicolon).
// ---------------------------------------------------------------------------
#define CUDA_CHECK(call)                                                        \
    do {                                                                        \
        cudaError_t err__ = (call);                                             \
        if (err__ != cudaSuccess) {                                            \
            std::fprintf(stderr, "CUDA error %s at %s:%d -> %s\n",             \
                         #call, __FILE__, __LINE__, cudaGetErrorString(err__)); \
            throw std::runtime_error("CUDA call failed");                       \
        }                                                                       \
    } while (0)

// ===========================================================================
// Device (GPU) code
// ===========================================================================

// __device__ means "runs on the GPU, callable only from other GPU code".
// This is the same force curve as the CPU version.
__device__ inline float forceCurveDevice(float r, float a, float beta)
{
    if (r < beta)
        return r / beta - 1.0f;
    if (r < 1.0f)
        return a * (1.0f - fabsf(2.0f * r - 1.0f - beta) / (1.0f - beta));
    return 0.0f;
}

// __global__ means "a kernel": runs on the GPU, launched from the CPU. Every
// GPU thread runs this same function, but with a different `i`, so thousands of
// particles are processed at once.
//
// Pass 1: each thread computes the new velocity for ONE particle by looking at
// all the others. It only reads positions and writes its own velocity, so
// threads never step on each other.
__global__ void computeForcesKernel(
    const float* px, const float* py,
    float* vx, float* vy,
    const int* type, const float* attraction,
    int n, int typeCount,
    float rMax, float beta, float forceFactor, float friction, float dt,
    float w, float h)
{
    // This thread's particle index. blockIdx/blockDim/threadIdx are built-in
    // CUDA variables describing where this thread sits in the launch grid.
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;   // guard: the last block may have spare threads

    const float aix = px[i];
    const float aiy = py[i];
    const int   ti  = type[i];

    float fx = 0.0f;
    float fy = 0.0f;

    for (int j = 0; j < n; ++j)
    {
        if (j == i) continue;

        float dx = px[j] - aix;
        float dy = py[j] - aiy;

        // Minimum image convention (toroidal wrap), same as the CPU path.
        if (dx >  w * 0.5f) dx -= w;
        if (dx < -w * 0.5f) dx += w;
        if (dy >  h * 0.5f) dy -= h;
        if (dy < -h * 0.5f) dy += h;

        const float dist = sqrtf(dx * dx + dy * dy);
        if (dist > 0.0f && dist < rMax)
        {
            const float a_ij = attraction[ti * typeCount + type[j]];
            const float f    = forceCurveDevice(dist / rMax, a_ij, beta);
            fx += (dx / dist) * f;
            fy += (dy / dist) * f;
        }
    }

    fx *= rMax * forceFactor;
    fy *= rMax * forceFactor;

    vx[i] = vx[i] * friction + fx * dt;
    vy[i] = vy[i] * friction + fy * dt;
}

// Pass 2: move each particle by its velocity and wrap it into the window.
// Split from pass 1 so that no thread reads a position another thread has
// already moved this frame.
__global__ void integrateKernel(
    float* px, float* py, const float* vx, const float* vy,
    int n, float dt, float w, float h)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;

    float x = px[i] + vx[i] * dt;
    float y = py[i] + vy[i] * dt;

    if (x < 0.0f) x += w;
    if (x >= w)   x -= w;
    if (y < 0.0f) y += h;
    if (y >= h)   y -= h;

    px[i] = x;
    py[i] = y;
}

// ---- Spatial-grid kernels -------------------------------------------------

// Step 1: work out which cell each particle is in, and seed the index array
// with 0,1,2,... (the identity) ready to be sorted.
__global__ void assignCellsKernel(
    const float* px, const float* py, int* cellId, int* index,
    int n, int cols, int rows, float cellW, float cellH)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;

    int cx = min(max(static_cast<int>(px[i] / cellW), 0), cols - 1);
    int cy = min(max(static_cast<int>(py[i] / cellH), 0), rows - 1);

    cellId[i] = cy * cols + cx;
    index[i]  = i;
}

// Step 3 (step 2 is the Thrust sort on the host side): after sorting, particles
// in the same cell are contiguous in `index`. This finds, for each cell, where
// its run of particles starts and ends by spotting the boundaries where the
// sorted cell id changes.
__global__ void findCellBoundsKernel(
    const int* sortedCellId, int* cellStart, int* cellEnd, int n)
{
    int k = blockIdx.x * blockDim.x + threadIdx.x;
    if (k >= n) return;

    int c = sortedCellId[k];
    if (k == 0 || sortedCellId[k - 1] != c) cellStart[c] = k;
    if (k == n - 1 || sortedCellId[k + 1] != c) cellEnd[c] = k + 1;
}

// Step 4: the grid version of the force kernel. Instead of scanning all N
// particles, each thread visits only the 3x3 block of cells around its own,
// and within those cells walks the sorted index ranges.
__global__ void computeForcesGridKernel(
    const float* px, const float* py, float* vx, float* vy,
    const int* type, const float* attraction,
    const int* index, const int* cellStart, const int* cellEnd,
    int n, int typeCount, int cols, int rows, float cellW, float cellH,
    float rMax, float beta, float forceFactor, float friction, float dt,
    float w, float h)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n) return;

    const float aix = px[i];
    const float aiy = py[i];
    const int   ti  = type[i];

    const int cx = min(max(static_cast<int>(aix / cellW), 0), cols - 1);
    const int cy = min(max(static_cast<int>(aiy / cellH), 0), rows - 1);

    float fx = 0.0f;
    float fy = 0.0f;

    for (int dy = -1; dy <= 1; ++dy)
    {
        const int ny = (cy + dy + rows) % rows;
        for (int dx = -1; dx <= 1; ++dx)
        {
            const int nx = (cx + dx + cols) % cols;
            const int c  = ny * cols + nx;

            const int start = cellStart[c];
            const int end   = cellEnd[c];

            for (int k = start; k < end; ++k)
            {
                const int j = index[k];
                if (j == i) continue;

                float ddx = px[j] - aix;
                float ddy = py[j] - aiy;

                if (ddx >  w * 0.5f) ddx -= w;
                if (ddx < -w * 0.5f) ddx += w;
                if (ddy >  h * 0.5f) ddy -= h;
                if (ddy < -h * 0.5f) ddy += h;

                const float dist = sqrtf(ddx * ddx + ddy * ddy);
                if (dist > 0.0f && dist < rMax)
                {
                    const float a_ij = attraction[ti * typeCount + type[j]];
                    const float f    = forceCurveDevice(dist / rMax, a_ij, beta);
                    fx += (ddx / dist) * f;
                    fy += (ddy / dist) * f;
                }
            }
        }
    }

    fx *= rMax * forceFactor;
    fy *= rMax * forceFactor;

    vx[i] = vx[i] * friction + fx * dt;
    vy[i] = vy[i] * friction + fy * dt;
}

// ===========================================================================
// Host (CPU) code: the class methods that drive the GPU
// ===========================================================================

GpuSimulation::GpuSimulation(const Config& config)
    : m_config(config)
{
    if (m_config.attraction.empty())
        m_config.randomizeAttraction();

    m_count = m_config.totalParticles();

    setupGrid();
    allocate();
    uploadAttraction();
    reset();

    // Report which GPU we are using -- a nice confirmation it really is running
    // on the 4080 and not silently falling back.
    int dev = 0;
    cudaDeviceProp prop{};
    if (cudaGetDevice(&dev) == cudaSuccess &&
        cudaGetDeviceProperties(&prop, dev) == cudaSuccess)
    {
        std::cout << "GPU backend: " << prop.name
                  << " (" << prop.multiProcessorCount << " SMs, "
                  << m_count << " particles)" << std::endl;
    }
}

GpuSimulation::~GpuSimulation()
{
    freeDevice();
}

void GpuSimulation::setupGrid()
{
    const float w = static_cast<float>(m_config.windowWidth);
    const float h = static_cast<float>(m_config.windowHeight);

    const float cell = std::max(m_config.rMax, 1.f);
    m_cols = std::max(1, static_cast<int>(w / cell));
    m_rows = std::max(1, static_cast<int>(h / cell));

    // Need at least 3 cells per axis for the wrapped 3x3 scan not to revisit a
    // cell; otherwise fall back to the brute-force kernel.
    m_useGrid = (m_cols >= 3 && m_rows >= 3);

    m_cellW = w / static_cast<float>(m_cols);
    m_cellH = h / static_cast<float>(m_rows);
    m_numCells = m_cols * m_rows;
}

void GpuSimulation::allocate()
{
    const size_t nBytes = static_cast<size_t>(m_count) * sizeof(float);

    CUDA_CHECK(cudaMalloc(&d_posX, nBytes));
    CUDA_CHECK(cudaMalloc(&d_posY, nBytes));
    CUDA_CHECK(cudaMalloc(&d_velX, nBytes));
    CUDA_CHECK(cudaMalloc(&d_velY, nBytes));
    CUDA_CHECK(cudaMalloc(&d_type, static_cast<size_t>(m_count) * sizeof(int)));

    const size_t matN = static_cast<size_t>(m_config.typeCount) * m_config.typeCount;
    CUDA_CHECK(cudaMalloc(&d_attraction, matN * sizeof(float)));

    // Grid working arrays.
    CUDA_CHECK(cudaMalloc(&d_cellId,    static_cast<size_t>(m_count) * sizeof(int)));
    CUDA_CHECK(cudaMalloc(&d_index,     static_cast<size_t>(m_count) * sizeof(int)));
    CUDA_CHECK(cudaMalloc(&d_cellStart, static_cast<size_t>(m_numCells) * sizeof(int)));
    CUDA_CHECK(cudaMalloc(&d_cellEnd,   static_cast<size_t>(m_numCells) * sizeof(int)));

    h_posX.resize(m_count);
    h_posY.resize(m_count);
}

void GpuSimulation::freeDevice()
{
    // cudaFree(nullptr) is safe, so this works even if allocation half-failed.
    cudaFree(d_posX);
    cudaFree(d_posY);
    cudaFree(d_velX);
    cudaFree(d_velY);
    cudaFree(d_type);
    cudaFree(d_attraction);
    cudaFree(d_cellId);
    cudaFree(d_index);
    cudaFree(d_cellStart);
    cudaFree(d_cellEnd);
}

void GpuSimulation::uploadAttraction()
{
    // Flatten the 2D attraction matrix (vector<vector<float>>) into one
    // contiguous array, because GPU memory is flat.
    std::vector<float> flat;
    flat.reserve(static_cast<size_t>(m_config.typeCount) * m_config.typeCount);
    for (const std::vector<float>& row : m_config.attraction)
        for (float v : row)
            flat.push_back(v);

    CUDA_CHECK(cudaMemcpy(d_attraction, flat.data(),
                          flat.size() * sizeof(float), cudaMemcpyHostToDevice));
}

void GpuSimulation::reset()
{
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> xDist(0.f, static_cast<float>(m_config.windowWidth));
    std::uniform_real_distribution<float> yDist(0.f, static_cast<float>(m_config.windowHeight));

    // Build the particles on the host first (so particles() can render them),
    // then push the data up to the GPU.
    m_particles.clear();
    m_particles.reserve(m_count);

    std::vector<int> types(m_count);

    int idx = 0;
    for (int type = 0; type < m_config.typeCount; ++type)
    {
        for (int n = 0; n < m_config.particlesPerType; ++n)
        {
            Particle p;
            p.type = type;
            p.position = {xDist(rng), yDist(rng)};
            m_particles.push_back(p);

            h_posX[idx] = p.position.x;
            h_posY[idx] = p.position.y;
            types[idx]  = type;
            ++idx;
        }
    }

    uploadState();

    // Positions and types to the GPU; velocities start at zero.
    CUDA_CHECK(cudaMemcpy(d_type, types.data(),
                          types.size() * sizeof(int), cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemset(d_velX, 0, static_cast<size_t>(m_count) * sizeof(float)));
    CUDA_CHECK(cudaMemset(d_velY, 0, static_cast<size_t>(m_count) * sizeof(float)));
}

void GpuSimulation::uploadState()
{
    const size_t nBytes = static_cast<size_t>(m_count) * sizeof(float);
    CUDA_CHECK(cudaMemcpy(d_posX, h_posX.data(), nBytes, cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(d_posY, h_posY.data(), nBytes, cudaMemcpyHostToDevice));
}

void GpuSimulation::update()
{
    if (m_count == 0) return;

    // Launch configuration: 256 threads per block, enough blocks to cover all
    // particles. The "+ threads - 1" rounds the division up.
    const int threads = 256;
    const int blocks  = (m_count + threads - 1) / threads;

    const float w = static_cast<float>(m_config.windowWidth);
    const float h = static_cast<float>(m_config.windowHeight);

    if (m_useGrid)
    {
        // 1. Tag each particle with its cell.
        assignCellsKernel<<<blocks, threads>>>(
            d_posX, d_posY, d_cellId, d_index,
            m_count, m_cols, m_rows, m_cellW, m_cellH);
        CUDA_CHECK(cudaGetLastError());

        // 2. Sort particle indices by cell id (parallel sort on the GPU).
        thrust::device_ptr<int> keys(d_cellId);
        thrust::device_ptr<int> vals(d_index);
        thrust::sort_by_key(thrust::device, keys, keys + m_count, vals);

        // 3. Find each cell's [start, end) range. Empty cells stay 0,0.
        CUDA_CHECK(cudaMemset(d_cellStart, 0, static_cast<size_t>(m_numCells) * sizeof(int)));
        CUDA_CHECK(cudaMemset(d_cellEnd,   0, static_cast<size_t>(m_numCells) * sizeof(int)));
        findCellBoundsKernel<<<blocks, threads>>>(d_cellId, d_cellStart, d_cellEnd, m_count);
        CUDA_CHECK(cudaGetLastError());

        // 4. Forces from neighbouring cells only.
        computeForcesGridKernel<<<blocks, threads>>>(
            d_posX, d_posY, d_velX, d_velY, d_type, d_attraction,
            d_index, d_cellStart, d_cellEnd,
            m_count, m_config.typeCount, m_cols, m_rows, m_cellW, m_cellH,
            m_config.rMax, m_config.beta, m_config.forceFactor,
            m_config.friction, m_config.dt, w, h);
        CUDA_CHECK(cudaGetLastError());
    }
    else
    {
        // Grid too coarse to help: brute force over all particles.
        computeForcesKernel<<<blocks, threads>>>(
            d_posX, d_posY, d_velX, d_velY, d_type, d_attraction,
            m_count, m_config.typeCount,
            m_config.rMax, m_config.beta, m_config.forceFactor,
            m_config.friction, m_config.dt, w, h);
        CUDA_CHECK(cudaGetLastError());
    }

    integrateKernel<<<blocks, threads>>>(
        d_posX, d_posY, d_velX, d_velY, m_count, m_config.dt, w, h);
    CUDA_CHECK(cudaGetLastError());

    // Copy the updated positions back to the host so main.cpp can draw them.
    // cudaMemcpy waits for the kernels to finish, so the data is ready here.
    const size_t nBytes = static_cast<size_t>(m_count) * sizeof(float);
    CUDA_CHECK(cudaMemcpy(h_posX.data(), d_posX, nBytes, cudaMemcpyDeviceToHost));
    CUDA_CHECK(cudaMemcpy(h_posY.data(), d_posY, nBytes, cudaMemcpyDeviceToHost));

    for (int i = 0; i < m_count; ++i)
        m_particles[i].position = {h_posX[i], h_posY[i]};
}
