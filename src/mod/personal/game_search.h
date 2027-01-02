#pragma once
#include <nlohmann/json.hpp>
#include <string>

struct GameSearchStatus {
  bool           busy = false;
  std::string    error;
  nlohmann::json response;
  std::string    progress;
};

// Render-thread entry points. Capture and all managed calls happen later on the game thread.
bool             RequestGameSearch(std::string question);
void             CancelGameSearch();
GameSearchStatus GetGameSearchStatus();
