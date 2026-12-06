#include "config.h"
#include "fleet_state.h"
#include <chrono>
#include <set>
#include <mutex>
#include <spdlog/spdlog.h>
#include <thread>
#include <vector>

/**
 * BotManager handles the background logic for automation features.
 * It monitors the global fleet states and executes commands based on Config settings.
 */
class BotManager
{
public:
  static void Update()
  {
    const auto& cfg = Config::Get();
    // Global master switch from config
    if (!cfg.enableBotIntegration)
      return;

    std::vector<int> fleetsAtRisk;

    {
      // Lock the global fleet state mutex defined in fleet_state.h
      std::lock_guard<std::mutex> lock(g_fleetMutex);

      // Iterate through the global map of fleet states
      // pair.first is the int key, pair.second is the FleetState object
      for (auto& [internalId, state] : g_fleetStates) {
        // Accessing the attributes map inside FleetState
        // Key -8: current cargo, Key -9: max cargo
        auto itCurrent = state.attributes.find(-8);
        auto itMax     = state.attributes.find(-9);

        // Skip if this fleet doesn't have the required cargo attributes yet
        if (itCurrent == state.attributes.end() || itMax == state.attributes.end())
          continue;

        double currentVal = itCurrent->second;
        double maxVal     = itMax->second;

        // Safety check to avoid division by zero
        if (maxVal <= 0)
          continue;

        // Calculate fill percentage
        float fillPct = (100.0f * (float)currentVal) / (float)maxVal;

        // Check if auto-recall is enabled and if we are at or above the threshold
        if (cfg.botAutoRecallEnabled) {
          if (fillPct >= static_cast<float>(cfg.botRecallThresholdPct)) {
            fleetsAtRisk.push_back(internalId);
          }
        }
      }
    }

    static std::set<int> warnedFleets;
    for (int id : fleetsAtRisk) {
      if (warnedFleets.insert(id).second) {
        spdlog::warn("[CargoGuard] Fleet {} is above cargo threshold. Manual recall is recommended; no automatic recall was sent.", id);
      }
    }
  }

  /**
   * Background loop to be run in a dedicated thread.
   */
  static void MonitorLoop()
  {
    // Simple loop with a sleep to prevent high CPU usage
    while (true) {
      Update();
      // Poll every 5 seconds
      std::this_thread::sleep_for(std::chrono::seconds(5));
    }
  }
};
