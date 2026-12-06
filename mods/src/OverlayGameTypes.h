#pragma once

#include <cstdint>

/**
 * Minimal structs for overlay use.
 * These act as offsets/wrappers for the actual IL2CPP memory layout.
 */

// Represents a deployed fleet's unique identifier
struct FleetDeployedData {
  uint64_t ID;
};

// Found within the scanning/combat UI logic
struct BattleTargetData {
  FleetDeployedData* TargetFleetDeployedData;
};

// Data for a specific player's fleet
struct FleetPlayerData {
  uint64_t Id;
  void*    Address; // Pointer to the underlying GameObject or IL2CPP Class instance
};

// Global manager for accessing fleet-related data
struct FleetsManager {
  /**
   * Typically implemented by finding the static instance pointer
   * in the GameAssembly.dll memory space.
   */
  static FleetsManager* GetInstance();

  /**
   * Accesses the list of player fleets by index.
   * Often used to iterate through visible ships in the galaxy view.
   */
  FleetPlayerData* GetFleetPlayerData(int index);
};

// Widget struct used for scanning targets before engagement
struct PreScanTargetWidget {
  /**
   * Offset into the UI component that holds the target's data.
   * Useful for extracting the Target ID for the Battle Log Analyzer.
   */
  BattleTargetData* _battleTargetData;
};

/**
 * Example Usage for Overlay Logic:
 void RenderOverlay() {
 * FleetsManager* manager = FleetsManager::GetInstance();
 * if (manager) {
 * FleetPlayerData* player = manager->GetFleetPlayerData(0);
 * // Logic to draw player info...
 * }
 * }
 */
