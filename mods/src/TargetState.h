#pragma once

struct TargetInfo {
  void* gameObject = nullptr;
  int   id         = -1;
};

extern TargetInfo g_CurrentTarget;
