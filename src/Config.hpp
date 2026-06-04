#pragma once

#include <SFML/Graphics/Color.hpp>

#include <random>
#include <vector>

// Config is the single place where you tweak the simulation.
//
// Every field has a default value (the `= ...` part), so you can create a
// Config with `Config cfg;` and immediately have a working setup, then change
// whatever you want before handing it to the Simulation.
//
// Edit these defaults and rebuild, or change them at runtime from main.cpp.
struct Config
{
    // ---- Window -----------------------------------------------------------
    unsigned int windowWidth  = 800;
    unsigned int windowHeight = 600;
    unsigned int frameRateLimit = 60;

    // ---- Particle system --------------------------------------------------
    int   typeCount        = 4;     // number of distinct species (colours)
    int   particlesPerType = 250;   // how many particles to spawn per species
    float particleRadius   = 2.5f;  // draw size in pixels

    // Which backend to start on. false = CPU (spatial grid), true = GPU (CUDA).
    // You can also toggle live with the G key.
    bool  useGpu = false;

    // ---- Physics ----------------------------------------------------------
    // The model: within rMax, a particle is pushed away if it is closer than
    // (beta * rMax) -- a "personal space" core -- and is attracted or repelled
    // beyond that according to the attraction matrix.
    float dt          = 0.015f;  // simulation timestep (smaller = more stable)
    float friction    = 0.10f;   // fraction of velocity kept each step (0..1, lower = more drag)
    float rMax        = 90.f;    // maximum interaction distance, in pixels
    float beta        = 0.30f;   // size of the repulsive core, as a fraction of rMax
    float forceFactor = 8.f;     // global strength multiplier

    // ---- Appearance -------------------------------------------------------
    // One colour per species. If you raise typeCount above the number of
    // colours here, the simulation reuses colours by wrapping around.
    std::vector<sf::Color> colors = {
        sf::Color::Red,
        sf::Color(80, 200, 120),   // green
        sf::Color(80, 160, 255),   // blue
        sf::Color(240, 200, 60),   // yellow
        sf::Color(200, 80, 220),   // magenta
    };

    // ---- Attraction matrix ------------------------------------------------
    // attraction[i][j] = how strongly type i is pulled toward type j.
    //   positive value -> attraction,  negative value -> repulsion.
    // Roughly in the range [-1, 1]. Note it is NOT symmetric: red can chase
    // blue while blue flees red. That asymmetry is what creates lifelike chases.
    //
    // Left empty by default; call randomizeAttraction() to fill it in.
    std::vector<std::vector<float>> attraction;

    // Total number of particles in the simulation.
    int totalParticles() const { return typeCount * particlesPerType; }

    // Fill the attraction matrix with random values in [-1, 1].
    // Pass a seed to reproduce the same "world" every run, or use a random
    // device (the default) for a fresh world each time.
    void randomizeAttraction(unsigned int seed = std::random_device{}())
    {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> dist(-1.f, 1.f);

        attraction.assign(typeCount, std::vector<float>(typeCount, 0.f));
        for (int i = 0; i < typeCount; ++i)
            for (int j = 0; j < typeCount; ++j)
                attraction[i][j] = dist(rng);
    }
};
