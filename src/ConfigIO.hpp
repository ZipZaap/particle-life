#pragma once

#include "Config.hpp"

#include <string>

// Load settings from a JSON file into `config`.
//
// Design notes (these are deliberate, and good habits in C++):
//  * Any field missing from the file keeps the default already in `config`,
//    so a partial or even empty JSON file still works.
//  * We return a bool for success and write a human-readable reason into
//    `error` on failure, instead of throwing. The caller decides what to do
//    (here: print a warning and carry on with defaults).
//
// Returns true if the file was found and parsed, false otherwise.
bool loadConfigFromFile(const std::string& path, Config& config, std::string& error);
