#include "discord_client.h"
#include <iostream>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

DiscordClient::DiscordClient(const std::string& host, int port)
{
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    std::cerr << "DiscordClient: failed to create socket\n";
    sock = INVALID_SOCKET;
    return;
  }

  sockaddr_in serverAddr{};
  serverAddr.sin_family = AF_INET;
  serverAddr.sin_port   = htons(port);
  inet_pton(AF_INET, host.c_str(), &serverAddr.sin_addr);

  if (connect(s, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
    std::cerr << "DiscordClient: failed to connect\n";
    closesocket(s);
    sock = INVALID_SOCKET;
    return;
  }

  sock = s;
}

void DiscordClient::sendJson(const nlohmann::json& j)
{
  if (sock == INVALID_SOCKET)
    return;

  std::string msg    = j.dump() + "\n";
  int         result = send(sock, msg.c_str(), (int)msg.size(), 0);

  if (result == SOCKET_ERROR) {
    std::cerr << "DiscordClient: send failed\n";
    // optional: reconnect logic here
  }
}

DiscordClient::~DiscordClient()
{
  if (sock != INVALID_SOCKET)
    closesocket(sock);
}
