#pragma once

#include "Config.hpp"

#include <string>

// Load settings from a JSON file into `config`.
// Returns true if the file was found and parsed, false otherwise.
bool loadConfigFromFile(const std::string& path, Config& config, std::string& error);
