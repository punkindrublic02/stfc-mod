#pragma once

#include "config.h"
#include <functional>
#include <string>

namespace PatchManager
{

// Inline declaration is fine — definition must be in a .cc file or also inline.
inline void HookFunction(const std::string& name, void* hook, void** original);

// Correct declaration for your patch reapplication logic
void ReapplyPatches(Config& cfg);

// Patch entry used by your patch table
struct Patch {
  std::string           name;    // Patch name for logging
  std::function<void()> install; // Installer function (void() signature)
  bool*                 enabled; // Pointer to config flag
};

} // namespace PatchManager
