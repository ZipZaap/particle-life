#include "Config.hpp"
#include "ConfigIO.hpp"
#include "GpuSimulation.hpp"
#include "ISimulation.hpp"
#include "Simulation.hpp"

#include <SFML/Graphics.hpp>

#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

namespace
{
    // Build the requested backend. If the GPU is asked for but fails to
    // initialise (no CUDA device, out of memory, ...), fall back to the CPU so
    // the program still runs. Returns a unique_ptr -- a smart pointer that owns
    // the object and deletes it automatically, so we never leak.
    std::unique_ptr<ISimulation> makeSimulation(const Config& config, bool useGpu)
    {
        if (useGpu)
        {
            try
            {
                return std::make_unique<GpuSimulation>(config);
            }
            catch (const std::exception& e)
            {
                std::cout << "GPU backend unavailable (" << e.what()
                          << "); using CPU instead." << std::endl;
            }
        }
        return std::make_unique<Simulation>(config);
    }
}

int main(int argc, char* argv[])
{
    // Where to read settings from: the first command-line argument if given,
    // otherwise the config.json baked in at build time (see CMakeLists.txt).
#ifndef DEFAULT_CONFIG_PATH
#define DEFAULT_CONFIG_PATH "config.json"   // fallback if the build did not set it
#endif
    const std::string configPath = (argc > 1) ? argv[1] : DEFAULT_CONFIG_PATH;

    // 1. Load configuration (defaults, overlaid by the JSON file).
    Config config;
    std::string error;
    if (loadConfigFromFile(configPath, config, error))
        std::cout << "Loaded config from " << configPath << std::endl;
    else
        std::cout << "Config note (" << configPath << "): " << error << std::endl;

    if (config.attraction.empty())
        config.randomizeAttraction();

    // 2. Build the chosen backend behind the common interface.
    bool useGpu = config.useGpu;
    std::unique_ptr<ISimulation> simulation = makeSimulation(config, useGpu);

    // 3. Open the window.
    sf::RenderWindow window(
        sf::VideoMode({config.windowWidth, config.windowHeight}),
        "Particle Life");
    window.setFramerateLimit(config.frameRateLimit);

    sf::CircleShape dot(config.particleRadius);
    dot.setOrigin({config.particleRadius, config.particleRadius});

    bool paused = false;

    while (window.isOpen())
    {
        // ---- Input --------------------------------------------------------
        while (const std::optional event = window.pollEvent())
        {
            if (event->is<sf::Event::Closed>())
                window.close();

            if (const auto* key = event->getIf<sf::Event::KeyPressed>())
            {
                if (key->code == sf::Keyboard::Key::Escape)
                    window.close();
                else if (key->code == sf::Keyboard::Key::Space)
                    paused = !paused;
                else if (key->code == sf::Keyboard::Key::R)
                {
                    // New random world: fresh matrix + fresh positions.
                    config.randomizeAttraction();
                    simulation = makeSimulation(config, useGpu);
                }
                else if (key->code == sf::Keyboard::Key::N)
                    simulation->reset();               // same matrix, new positions
                else if (key->code == sf::Keyboard::Key::G)
                {
                    // Toggle between CPU and GPU backends, keeping the same config.
                    useGpu = !useGpu;
                    simulation = makeSimulation(config, useGpu);
                }
                else if (key->code == sf::Keyboard::Key::L)
                {
                    // Reload config.json from disk without restarting.
                    Config reloaded;
                    std::string err;
                    if (loadConfigFromFile(configPath, reloaded, err))
                        std::cout << "Reloaded config from " << configPath << std::endl;
                    else
                        std::cout << "Reload failed (" << configPath << "): " << err << std::endl;

                    if (reloaded.attraction.empty())
                        reloaded.randomizeAttraction();

                    config = reloaded;
                    useGpu = config.useGpu;
                    simulation = makeSimulation(config, useGpu);
                    dot.setRadius(config.particleRadius);
                    dot.setOrigin({config.particleRadius, config.particleRadius});
                }
            }
        }

        // ---- Physics ------------------------------------------------------
        if (!paused)
            simulation->update();

        // ---- Render -------------------------------------------------------
        window.clear(sf::Color::Black);

        const Config& cfg = simulation->config();
        for (const Particle& p : simulation->particles())
        {
            dot.setFillColor(cfg.colors[p.type % cfg.colors.size()]);
            dot.setPosition(p.position);
            window.draw(dot);
        }

        window.display();

        // Show the active backend (and pause state) in the title bar.
        window.setTitle(std::string("Particle Life  -  ") + simulation->backendName()
                        + (paused ? "  [paused]" : ""));
    }
}
