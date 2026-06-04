#pragma once

#include "Config.hpp"
#include "ISimulation.hpp"
#include "Particle.hpp"

#include <vector>

// Simulation owns the particles and advances the physics one step at a time.
class Simulation : public ISimulation
{
public:
    // Build a simulation from a configuration.
    explicit Simulation(const Config& config);

    void reset()  override;
    void update() override;

    // Read-only access for the renderer in main.cpp.
    const std::vector<Particle>& particles() const override { return m_particles; }
    const Config&                config()    const override { return m_config; }

    const char* backendName() const override { return "CPU (spatial grid)"; }

private:
    // The Particle Life force curve. `r` is the distance normalised to [0, 1]
    // (actual distance / rMax). `a` is the attraction value from the matrix.
    // Returns a signed scalar: negative = push apart, positive = pull together.
    float forceCurve(float r, float a) const;

    // The force particle `b` exerts on particle `a`, accounting for the
    // toroidal wrap. Returns {0,0} if they are out of range or identical.
    sf::Vector2f interaction(const Particle& a, const Particle& b) const;

    void setupGrid();
    void rebuildGrid();

    Config                m_config;
    std::vector<Particle> m_particles;

    // ---- Spatial grid -----------------------------------------------------
    // The world is divided into a grid of cells, each at least rMax wide/tall.
    // m_cells[cy * m_cols + cx] holds the indices of the particles in that cell.
    // Because forces vanish beyond rMax, each particle only needs to look at
    // its own cell and the 8 cells around it - not all the others.
    bool  m_useGrid = false;
    int   m_cols = 1;
    int   m_rows = 1;
    float m_cellW = 1.f;
    float m_cellH = 1.f;
    std::vector<std::vector<int>> m_cells;
};
