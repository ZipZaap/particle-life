#include "ConfigIO.hpp"

#include <nlohmann/json.hpp>

#include <fstream>

// Pull in the JSON type under a short name. `nlohmann::json` is a single type
// that can hold an object, array, number, string, etc. -- like a Python dict.
using json = nlohmann::json;

namespace
{
    // Small helper: read key `name` from object `j` into `out`, but only if it
    // exists. If it's absent, `out` is left untouched (keeping its default).
    // The template means this one function works for int, float, bool, ...
    template <typename T>
    void readInto(const json& j, const char* name, T& out)
    {
        if (j.contains(name) && !j.at(name).is_null())
            out = j.at(name).get<T>();
    }
}

bool loadConfigFromFile(const std::string& path, Config& config, std::string& error)
{
    std::ifstream file(path);
    if (!file)
    {
        error = "could not open file '" + path + "'";
        return false;
    }

    // Parsing can throw if the JSON is malformed; catch it and report cleanly
    // rather than letting the program crash.
    json j;
    try
    {
        file >> j;
    }
    catch (const json::parse_error& e)
    {
        error = std::string("invalid JSON: ") + e.what();
        return false;
    }

    try
    {
        if (j.contains("window"))
        {
            const json& w = j.at("window");
            readInto(w, "width",          config.windowWidth);
            readInto(w, "height",         config.windowHeight);
            readInto(w, "frameRateLimit", config.frameRateLimit);
        }

        if (j.contains("particles"))
        {
            const json& p = j.at("particles");
            readInto(p, "typeCount",        config.typeCount);
            readInto(p, "particlesPerType", config.particlesPerType);
            readInto(p, "radius",           config.particleRadius);
        }

        readInto(j, "useGpu", config.useGpu);

        if (j.contains("physics"))
        {
            const json& p = j.at("physics");
            readInto(p, "dt",          config.dt);
            readInto(p, "friction",    config.friction);
            readInto(p, "rMax",        config.rMax);
            readInto(p, "beta",        config.beta);
            readInto(p, "forceFactor", config.forceFactor);
        }

        // Colours: an array of [r, g, b] triples.
        if (j.contains("colors") && j.at("colors").is_array())
        {
            std::vector<sf::Color> colors;
            for (const json& c : j.at("colors"))
            {
                if (c.is_array() && c.size() >= 3)
                {
                    colors.push_back(sf::Color(
                        c[0].get<std::uint8_t>(),
                        c[1].get<std::uint8_t>(),
                        c[2].get<std::uint8_t>()));
                }
            }
            if (!colors.empty())
                config.colors = colors;
        }

        // Attraction matrix: an array of rows. If it's present and the size
        // matches typeCount, use it. Otherwise leave config.attraction empty
        // so the Simulation fills it with random values.
        if (j.contains("attraction") && j.at("attraction").is_array())
        {
            const json& m = j.at("attraction");
            const bool sizeOk =
                static_cast<int>(m.size()) == config.typeCount &&
                (m.empty() || static_cast<int>(m[0].size()) == config.typeCount);

            if (sizeOk)
            {
                std::vector<std::vector<float>> matrix;
                for (const json& row : m)
                    matrix.push_back(row.get<std::vector<float>>());
                config.attraction = matrix;
            }
            else
            {
                error = "attraction matrix size does not match typeCount ("
                      + std::to_string(config.typeCount)
                      + "); using a random matrix instead";
                // Not fatal: leave attraction empty -> Simulation randomizes.
                config.attraction.clear();
            }
        }
    }
    catch (const json::exception& e)
    {
        // A field had the wrong type (e.g. a string where a number was expected).
        error = std::string("error reading config: ") + e.what();
        return false;
    }

    return true;
}
