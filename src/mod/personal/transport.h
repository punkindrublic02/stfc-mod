#pragma once
#include <cstdint>
#include <nlohmann/json.hpp>
#include <vector>

void                        ConfigurePersonalTransport(bool desktop, bool python, uint64_t generation);
void                        PublishPersonalSnapshot(nlohmann::json snapshot);
void                        PublishPersonalEvent(nlohmann::json frame, uint64_t generation);
std::vector<nlohmann::json> TakePersonalCommands();
