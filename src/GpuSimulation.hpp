#pragma once

#include "Config.hpp"
#include "ISimulation.hpp"
#include "Particle.hpp"

#include <vector>

// GpuSimulation runs the same physics as Simulation, but on the GPU using CUDA.
//
// IMPORTANT: this header contains NO CUDA syntax. The raw pointers below are
// just plain C++ pointers that happen to point at GPU memory; the actual CUDA
// code (cudaMalloc, kernels, etc.) lives in GpuSimulation.cu. That separation
// lets main.cpp -- compiled by the normal MSVC compiler -- include this header
// without needing the CUDA compiler.
//
// Data layout note: on the CPU we stored an array of Particle structs. On the
// GPU we instead keep separate arrays for x, y, vx, vy ("structure of arrays").
// GPUs read memory fastest when neighbouring threads read neighbouring
// addresses, and SoA makes that happen.
class GpuSimulation : public ISimulation
{
public:
    explicit GpuSimulation(const Config& config);
    ~GpuSimulation() override;   // frees the GPU memory

    void reset()  override;
    void update() override;

    const std::vector<Particle>& particles() const override { return m_particles; }
    const Config&                config()    const override { return m_config; }

    const char* backendName() const override
    {
        return m_useGrid ? "GPU (CUDA, grid)" : "GPU (CUDA, brute-force)";
    }

private:
    void allocate();              // cudaMalloc the device arrays
    void freeDevice();            // cudaFree them
    void uploadState();           // copy host particle data up to the GPU
    void uploadAttraction();      // copy the attraction matrix up to the GPU
    void setupGrid();             // compute grid dimensions from window + rMax

    Config                m_config;
    std::vector<Particle> m_particles;   // host copy, kept in sync for rendering
    int                   m_count = 0;

    // Pointers into GPU ("device") memory. Named d_ by convention.
    float* d_posX = nullptr;
    float* d_posY = nullptr;
    float* d_velX = nullptr;
    float* d_velY = nullptr;
    int*   d_type = nullptr;
    float* d_attraction = nullptr;       // flattened typeCount x typeCount matrix

    // ---- Spatial grid (GPU) -----------------------------------------------
    // Same idea as the CPU grid, but the binning happens on the GPU each frame:
    //   d_cellId[k]    : which cell particle k is in (before sorting)
    //   d_index[k]     : particle indices, sorted by cell id
    //   d_cellStart[c] : first slot in d_index belonging to cell c
    //   d_cellEnd[c]   : one-past-the-last slot for cell c
    bool  m_useGrid  = false;     // false -> fall back to brute force
    int   m_cols     = 1;
    int   m_rows     = 1;
    int   m_numCells = 1;
    float m_cellW    = 1.f;
    float m_cellH    = 1.f;

    int*  d_cellId    = nullptr;
    int*  d_index     = nullptr;
    int*  d_cellStart = nullptr;
    int*  d_cellEnd   = nullptr;

    // Host-side staging buffers, reused each frame to move data to/from the GPU.
    std::vector<float> h_posX;
    std::vector<float> h_posY;
};
