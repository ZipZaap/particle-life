#include "Simulation.hpp"

#include <algorithm>
#include <cmath>
#include <random>

Simulation::Simulation(const Config& config)
    : m_config(config)
{
    // If the caller forgot to set up the matrix, give it one so we never
    // index into an empty vector.
    if (m_config.attraction.empty())
        m_config.randomizeAttraction();

    setupGrid();
    reset();
}

void Simulation::setupGrid()
{
    const float w = static_cast<float>(m_config.windowWidth);
    const float h = static_cast<float>(m_config.windowHeight);

    // Cells must be at least rMax across, so that a particle's interaction
    // range never reaches beyond the immediately neighbouring cells.
    const float cell = std::max(m_config.rMax, 1.f);
    m_cols = std::max(1, static_cast<int>(w / cell));
    m_rows = std::max(1, static_cast<int>(h / cell));

    // The 3x3 neighbour scan with wrap-around only works without visiting a
    // cell twice when there are at least 3 cells in each direction. If rMax is
    // so large the grid is tiny, fall back to checking all particles.
    m_useGrid = (m_cols >= 3 && m_rows >= 3);

    // Size each cell so the cells tile the world exactly (>= rMax by the above).
    m_cellW = w / static_cast<float>(m_cols);
    m_cellH = h / static_cast<float>(m_rows);

    m_cells.assign(static_cast<std::size_t>(m_cols) * m_rows, {});
}

void Simulation::rebuildGrid()
{
    // Empty every cell, keeping the allocated capacity so we are not constantly
    // asking the OS for memory each frame.
    for (std::vector<int>& cell : m_cells)
        cell.clear();

    for (int i = 0; i < static_cast<int>(m_particles.size()); ++i)
    {
        const Particle& p = m_particles[i];

        // Which column/row does this particle fall in? Clamp guards against a
        // particle sitting exactly on the far edge.
        int cx = std::clamp(static_cast<int>(p.position.x / m_cellW), 0, m_cols - 1);
        int cy = std::clamp(static_cast<int>(p.position.y / m_cellH), 0, m_rows - 1);

        m_cells[static_cast<std::size_t>(cy) * m_cols + cx].push_back(i);
    }
}

void Simulation::reset()
{
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> xDist(0.f, static_cast<float>(m_config.windowWidth));
    std::uniform_real_distribution<float> yDist(0.f, static_cast<float>(m_config.windowHeight));

    m_particles.clear();
    m_particles.reserve(m_config.totalParticles());

    // Spawn particlesPerType of each species, scattered uniformly.
    for (int type = 0; type < m_config.typeCount; ++type)
    {
        for (int n = 0; n < m_config.particlesPerType; ++n)
        {
            Particle p;
            p.type = type;
            p.position = {xDist(rng), yDist(rng)};
            m_particles.push_back(p);
        }
    }
}

float Simulation::forceCurve(float r, float a) const
{
    const float beta = m_config.beta;

    if (r < beta)
    {
        // Repulsive core: strong push at r=0, fading to 0 at r=beta.
        // This is what stops every particle collapsing into a single point.
        return r / beta - 1.f;
    }
    else if (r < 1.f)
    {
        // Interaction band: a triangle peaking halfway through the band.
        // Scaled by `a`, so the matrix controls attraction vs repulsion.
        return a * (1.f - std::abs(2.f * r - 1.f - beta) / (1.f - beta));
    }

    // Beyond rMax particles ignore each other entirely.
    return 0.f;
}

sf::Vector2f Simulation::interaction(const Particle& a, const Particle& b) const
{
    const float w = static_cast<float>(m_config.windowWidth);
    const float h = static_cast<float>(m_config.windowHeight);
    const float rMax = m_config.rMax;

    sf::Vector2f delta = b.position - a.position;

    // Minimum image convention: if b looks more than half a world away, it is
    // actually closer the other way around the wrap, so fold the offset back
    // into the [-w/2, w/2] (and [-h/2, h/2]) range. This keeps the force field
    // seamless across the toroidal edges.
    if (delta.x >  w * 0.5f) delta.x -= w;
    if (delta.x < -w * 0.5f) delta.x += w;
    if (delta.y >  h * 0.5f) delta.y -= h;
    if (delta.y < -h * 0.5f) delta.y += h;

    const float dist = std::sqrt(delta.x * delta.x + delta.y * delta.y);

    if (dist > 0.f && dist < rMax)
    {
        const float a_ij = m_config.attraction[a.type][b.type];
        const float f    = forceCurve(dist / rMax, a_ij);
        return (delta / dist) * f;
    }

    return {0.f, 0.f};
}

void Simulation::update()
{
    const float rMax = m_config.rMax;
    const float dt   = m_config.dt;
    const float w = static_cast<float>(m_config.windowWidth);
    const float h = static_cast<float>(m_config.windowHeight);

    // Sort particles into grid cells so each one only has to look at nearby
    // particles instead of all of them.
    rebuildGrid();

    const int n = static_cast<int>(m_particles.size());

    // Compute the new velocity for every particle from its neighbours only.
    for (int i = 0; i < n; ++i)
    {
        Particle& a = m_particles[i];
        sf::Vector2f totalForce{0.f, 0.f};

        if (m_useGrid)
        {
            // Which cell is particle a in?
            const int cx = std::clamp(static_cast<int>(a.position.x / m_cellW), 0, m_cols - 1);
            const int cy = std::clamp(static_cast<int>(a.position.y / m_cellH), 0, m_rows - 1);

            // Scan the 3x3 block of cells around it (wrapping at the edges so
            // the torus stays seamless). Only these cells can hold particles
            // within rMax.
            for (int dy = -1; dy <= 1; ++dy)
            {
                const int ny = (cy + dy + m_rows) % m_rows;
                for (int dx = -1; dx <= 1; ++dx)
                {
                    const int nx = (cx + dx + m_cols) % m_cols;
                    const std::vector<int>& cell =
                        m_cells[static_cast<std::size_t>(ny) * m_cols + nx];

                    for (int j : cell)
                    {
                        if (j == i)
                            continue;  // a particle exerts no force on itself
                        totalForce += interaction(a, m_particles[j]);
                    }
                }
            }
        }
        else
        {
            // Grid too coarse to help: fall back to checking every particle.
            for (int j = 0; j < n; ++j)
            {
                if (j == i)
                    continue;
                totalForce += interaction(a, m_particles[j]);
            }
        }

        totalForce *= rMax * m_config.forceFactor;

        // Apply drag, then add this step's acceleration.
        a.velocity *= m_config.friction;
        a.velocity += totalForce * dt;
    }

    // Move every particle and wrap its position into the visible area, using
    // the same w/h as above.
    for (Particle& p : m_particles)
    {
        p.position += p.velocity * dt;

        if (p.position.x < 0.f) p.position.x += w;
        if (p.position.x >= w)  p.position.x -= w;
        if (p.position.y < 0.f) p.position.y += h;
        if (p.position.y >= h)  p.position.y -= h;
    }
}
