// Local-only desktop snapshots and outbound Python/Node bridge frames. Workers never access game objects.
#if _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "transport.h"
#include <chrono>
#include <cpr/cpr.h>
#include <deque>
#include <format>
#include <mutex>
#include <thread>

namespace
{
struct PersonalTransport {
  std::mutex                  mutex;
  bool                        desktop = false, python = false;
  uint64_t                    generation = 0;
  uint64_t                    epoch      = 0;
  nlohmann::json              snapshot;
  std::deque<std::string>     events;
  size_t                      bytes = 0;
  std::vector<nlohmann::json> commands;
};
PersonalTransport& Transport()
{
  static auto* state = new PersonalTransport;
  return *state;
}
void DesktopWorker()
{
  auto& state = Transport();
  for (;;) {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    nlohmann::json snapshot;
    uint64_t       generation, epoch;
    {
      std::lock_guard lock(state.mutex);
      if (!state.desktop || state.snapshot.is_null())
        continue;
      snapshot   = state.snapshot;
      generation = state.generation;
      epoch      = state.epoch;
    }
    try {
      const auto response =
          cpr::Post(cpr::Url{"http://127.0.0.1:8788/api/native"}, cpr::Header{{"Content-Type", "application/json"}},
                    cpr::Body{snapshot.dump()}, cpr::Redirect{0, false}, cpr::ConnectTimeout{250}, cpr::Timeout{800});
      if (response.status_code != 200 || response.text.size() > 65536)
        continue;
      const auto reply = nlohmann::json::parse(response.text, nullptr, false);
      if (!reply.is_object() || !reply.contains("commands") || !reply["commands"].is_array())
        continue;
      std::lock_guard lock(state.mutex);
      if (!state.desktop || state.generation != generation || state.epoch != epoch)
        continue;
      for (const auto& command : reply["commands"])
        if (command.is_object() && state.commands.size() < 100)
          state.commands.push_back(command);
    } catch (const std::exception&) {
    }
  }
}
#if _WIN32
void PythonWorker()
{
  WSADATA data{};
  if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
    return;
  auto&    state                = Transport();
  SOCKET   socket               = INVALID_SOCKET;
  uint64_t connected_generation = 0;
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    std::string frame;
    uint64_t    generation;
    bool        enabled;
    {
      std::lock_guard lock(state.mutex);
      generation = state.generation;
      enabled    = state.python;
    }
    if (!enabled || generation != connected_generation) {
      if (socket != INVALID_SOCKET)
        closesocket(socket);
      socket               = INVALID_SOCKET;
      connected_generation = generation;
    }
    if (!enabled)
      continue;
    if (socket == INVALID_SOCKET) {
      socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
      if (socket == INVALID_SOCKET)
        continue;
      DWORD timeout = 1000;
      setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
      sockaddr_in address{};
      address.sin_family = AF_INET;
      address.sin_port   = htons(8094);
      inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
      if (connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        closesocket(socket);
        socket = INVALID_SOCKET;
        std::this_thread::sleep_for(std::chrono::seconds(2));
        continue;
      }
    }
    {
      std::lock_guard lock(state.mutex);
      if (!state.python || state.generation != generation || state.events.empty())
        continue;
      frame = std::move(state.events.front());
      state.events.pop_front();
      state.bytes -= frame.size();
    }
    // At-most-once best effort. Do not replay a possibly delivered event after a broken connection.
    frame.push_back('\n');
    size_t sent = 0;
    while (sent < frame.size()) {
      const auto count = send(socket, frame.data() + sent, static_cast<int>(frame.size() - sent), 0);
      if (count <= 0) {
        closesocket(socket);
        socket = INVALID_SOCKET;
        break;
      }
      sent += static_cast<size_t>(count);
    }
  }
}
#endif
} // namespace

void ConfigurePersonalTransport(bool desktop, bool python, uint64_t generation)
{
  static const bool started = [] {
    std::thread(DesktopWorker).detach();
#if _WIN32
    std::thread(PythonWorker).detach();
#endif
    return true;
  }();
  (void)started;
  auto&           state = Transport();
  std::lock_guard lock(state.mutex);
  if (state.generation != generation || state.python != python || state.desktop != desktop) {
    ++state.epoch;
    state.snapshot = nullptr;
    state.events.clear();
    state.bytes = 0;
    state.commands.clear();
  }
  state.desktop    = desktop;
  state.python     = python;
  state.generation = generation;
}
void PublishPersonalSnapshot(nlohmann::json snapshot)
{
  auto&           state = Transport();
  std::lock_guard lock(state.mutex);
  if (state.desktop || state.python) {
    const auto previous =
        state.snapshot.is_object() ? state.snapshot.value("pm", nlohmann::json::object()).value("account_id", "") : "";
    const auto next = snapshot.value("pm", nlohmann::json::object()).value("account_id", "");
    if (previous != next) {
      ++state.epoch;
      state.commands.clear();
      state.events.clear();
      state.bytes = 0;
    }
    state.snapshot = std::move(snapshot);
  }
}
void PublishPersonalEvent(nlohmann::json frame, uint64_t generation)
{
  auto&           state = Transport();
  std::lock_guard lock(state.mutex);
  if (!state.python || state.generation != generation)
    return;
  const auto account =
      state.snapshot.is_object() ? state.snapshot.value("pm", nlohmann::json::object()).value("account_id", "") : "";
  if (account.empty())
    return;
  frame["player_id"] = account;
  frame["captured_at"] =
      std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
  auto text = frame.dump();
  if (text.size() > 1024 * 1024)
    return;
  while (!state.events.empty() && (state.events.size() >= 256 || state.bytes + text.size() > 2 * 1024 * 1024)) {
    state.bytes -= state.events.front().size();
    state.events.pop_front();
  }
  state.bytes += text.size();
  state.events.push_back(std::move(text));
}
std::vector<nlohmann::json> TakePersonalCommands()
{
  auto&           state = Transport();
  std::lock_guard lock(state.mutex);
  auto            result = std::move(state.commands);
  state.commands.clear();
  return result;
}
