#pragma once

#include "overlaylog.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

void EnqueueForPython(const std::string& rawJson);
void EmitModEvent(const std::string& type, nlohmann::json payload = nlohmann::json::object());
void EmitBridgeSelfTest();
bool IsPythonBridgeConnected();
void EnqueueAllianceChatReply(const std::string& message, const std::string& channelId = "");

extern std::vector<NetworkRequest> g_NetworkHistory;
