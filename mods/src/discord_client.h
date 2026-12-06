#pragma once
#include "nlohmann/json.hpp"
#include <string>


#ifdef _WIN32
#include <winsock2.h>
#endif

class DiscordClient
{
public:
  // Connect to the relay server at host:port
  DiscordClient(const std::string& host, int port);

  // Send a JSON payload (newline-delimited)
  void sendJson(const nlohmann::json& j);

  // Send protobuf payload (placeholder)


  // Close socket and cleanup
  ~DiscordClient();

private:
  SOCKET sock = INVALID_SOCKET;
};
