#pragma once

#include <SFML/Graphics/Color.hpp>

#include <random>
#include <vector>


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
    // One colour per species. If typeCount > n_colors
    // the simulation reuses colours by wrapping around.
    std::vector<sf::Color> colors = {
        sf::Color::Red,
        sf::Color(80, 200, 120),   // green
        sf::Color(80, 160, 255),   // blue
        sf::Color(240, 200, 60),   // yellow
        sf::Color(200, 80, 220),   // magenta
    };

    // ---- Attraction matrix ------------------------------------------------
    std::vector<std::vector<float>> attraction;

    int totalParticles() const { return typeCount * particlesPerType; }

    // Fill the attraction matrix with random values in [-1, 1].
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
