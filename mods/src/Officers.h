// mods/src/Officers.h
#pragma once

#include <string>
#include <vector>

#include "il2cpp_includes.h"

struct OfficerInfo {
  std::string name;
  int         level;
  int         tier;
};

bool GetShipOfficers(Il2CppObject* shipObject, std::vector<OfficerInfo>& outOfficers);
