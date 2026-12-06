// TargetOverlay.h
#pragma once
#include <cstdint>

struct TargetInfo {
  void* gameObject; // raw pointer to the target object (or a wrapper)
  int   id;         // whatever identifier you can extract (UID, server id, etc.)
};

extern TargetInfo g_CurrentTarget;
