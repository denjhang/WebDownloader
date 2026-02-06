#pragma once

#include <string>
#include <vector>
#include <memory>

// Forward declaration
struct TabState;
struct AppState;

// Save all tabs state to JSON file
bool SaveProgress(const AppState& appState, const std::string& filename = "progress.json");

// Load tabs state from JSON file
bool LoadProgress(AppState& appState, const std::string& filename = "progress.json");
