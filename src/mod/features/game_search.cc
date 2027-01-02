// [control] game_search: read-only MCP conversations with fresh game-thread reads.
#include "personal/game_search.h"
#include "config.h"
#include "features/features.h"
#include "personal/game_read_logic.h"
#include "sync/http.h"
#include "sync/sync.h"

#include "game/game_search.h"

#include <chrono>
#include <condition_variable>
#include <cpr/cpr.h>
#include <il2cpp/enumerable.h>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace
{
using AgentJson = nlohmann::json;
struct AgentRead {
  std::string id, operation;
  AgentJson   arguments;
};
struct ModAgentState {
  std::mutex               mutex;
  std::condition_variable  wake;
  GameSearchStatus         status;
  std::string              question;
  std::optional<AgentRead> task;
  std::optional<AgentJson> result;
  uint64_t                 epoch = 0;
};
ModAgentState& ModAgent()
{
  static auto* state = new ModAgentState;
  return *state;
}
struct AgentCapture {
  std::string       call_id, operation;
  game_read::Filter filter;
  il2cpp::GcHandle  galaxy, iterator;
  int32_t           cursor = 0, matched = 0;
  uint64_t          epoch     = 0;
  bool              available = false;
  AgentJson         rows      = AgentJson::array();
};
AgentCapture agent_capture;
uint64_t     agent_game_generation = 0;
int64_t      AgentNow()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}
void EndAgentCapture()
{
  if (auto* iterator = agent_capture.iterator.Get<il2cpp::Enumerator>())
    if (auto* disposable = iterator->As<il2cpp::Disposable>())
      disposable->Dispose();
  agent_capture = {};
}
void ResetModAgent()
{
  agent_capture         = {}; // Teardown must not invoke methods on game objects.
  auto&           state = ModAgent();
  std::lock_guard lock(state.mutex);
  ++state.epoch;
  state.question.clear();
  state.task.reset();
  state.result.reset();
  state.status = {};
  state.wake.notify_all();
}
AgentJson AgentAddress(NodeAddress* address)
{
  if (!address)
    return nullptr;
  return {{"system_id", std::to_string(address->System())},
          {"galaxy_id", std::to_string(address->Galaxy())},
          {"instance", address->Instance()}};
}
AgentJson AgentSelectedFleet()
{
  auto* manager = FleetsManager::Existing();
  auto* fleet   = manager ? manager->GetSelectedFleetData() : nullptr;
  if (!fleet)
    return {{"available", false}, {"error", "no_selected_fleet"}};
  return {{"available", true},
          {"id", std::to_string(fleet->Id())},
          {"name", fleet->DisplayName()},
          {"level", fleet->Level()},
          {"address", AgentAddress(fleet->Address())},
          {"deployed", fleet->IsDeployed()},
          {"mining", fleet->IsMining()},
          {"state", static_cast<int32_t>(fleet->CurrentState())}};
}
void CompleteAgentRead(AgentJson result)
{
  result["captured_at"] = AgentNow();
  result["read_only"]   = true;
  auto&           state = ModAgent();
  std::lock_guard lock(state.mutex);
  if (state.task && state.task->id == agent_capture.call_id && state.epoch == agent_capture.epoch) {
    state.result = std::move(result);
    state.wake.notify_all();
  }
}
void AddAgentRow(AgentJson row)
{
  if (!game_read::Matches(agent_capture.filter, row))
    return;
  const auto index = agent_capture.matched++;
  if (index >= agent_capture.filter.offset
      && agent_capture.rows.size() < static_cast<size_t>(agent_capture.filter.limit))
    agent_capture.rows.push_back(std::move(row));
}
void AgentCaptureFrame()
{
  auto& state = ModAgent();
  {
    std::lock_guard lock(state.mutex);
    if (!agent_capture.call_id.empty()
        && (!state.task || state.task->id != agent_capture.call_id || state.epoch != agent_capture.epoch))
      EndAgentCapture();
    if (agent_capture.call_id.empty()) {
      if (!state.task || state.result)
        return;
      const auto filter = game_read::Parse(state.task->operation, state.task->arguments);
      if (!filter) {
        state.result = AgentJson{{"available", false}, {"error", "invalid_read_arguments"}};
        state.wake.notify_all();
        return;
      }
      agent_capture.call_id   = state.task->id;
      agent_capture.operation = state.task->operation;
      agent_capture.filter    = *filter;
      agent_capture.epoch     = state.epoch;
      auto* world             = GameWorldManager::Existing();
      agent_capture.galaxy =
          il2cpp::GcHandle::Strong(world ? reinterpret_cast<SearchWorld*>(world)->ViewingGalaxy() : nullptr);
      if (agent_capture.operation == "hostiles") {
        auto* deployment        = DeploymentManager::Existing();
        auto* fleets            = deployment ? deployment->GetDeployedFleets(1) : nullptr;
        agent_capture.iterator  = il2cpp::GcHandle::Strong(fleets ? fleets->GetEnumerator() : nullptr);
        agent_capture.available = static_cast<bool>(agent_capture.iterator);
      } else
        agent_capture.available = static_cast<bool>(agent_capture.galaxy);
    }
  }
  const auto operation = agent_capture.operation;
  auto*      galaxy    = agent_capture.galaxy.Get<SearchGalaxy>();
  auto*      world     = GameWorldManager::Existing();
  if (operation == "context") {
    CompleteAgentRead(
        {{"available", true},
         {"capabilities", {"context", "hostiles", "systems", "selected_fleet", "system_details"}},
         {"loaded_galaxy", galaxy != nullptr},
         {"galaxy_id", galaxy ? std::to_string(galaxy->GalaxyId()) : std::string{}},
         {"selected_fleet", AgentSelectedFleet()},
         {"coverage",
          "Already loaded client data only. No navigation, attacks, arbitrary calls or hidden server queries."}});
    EndAgentCapture();
    return;
  }
  if (operation == "selected_fleet") {
    CompleteAgentRead(AgentSelectedFleet());
    EndAgentCapture();
    return;
  }
  if (operation == "system_details") {
    const auto id         = std::stoll(agent_capture.filter.system);
    auto*      node       = world ? world->GetTreeNode(id) : nullptr;
    auto*      attributes = node ? node->ParsedAttributes() : nullptr;
    CompleteAgentRead({{"available", attributes != nullptr},
                       {"id", agent_capture.filter.system},
                       {"name", attributes ? attributes->Name() : std::string{}},
                       {"source", "cached_game_metadata"},
                       {"coverage", "Cached system name only; reachability and current spawns are not inferred."}});
    EndAgentCapture();
    return;
  }
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(3);
  if (operation == "systems") {
    auto* ids               = galaxy ? galaxy->NodeIds() : nullptr;
    auto* levels            = galaxy ? galaxy->Levels() : nullptr;
    agent_capture.available = ids && world;
    while (ids && world && agent_capture.cursor < ids->Count()) {
      const auto index      = agent_capture.cursor++;
      const auto id         = (*ids)[index];
      auto*      node       = world->GetTreeNode(id);
      auto*      attributes = node ? node->ParsedAttributes() : nullptr;
      const auto name       = attributes ? attributes->Name() : std::string{};
      if (!name.empty()) {
        AgentJson row{
            {"id", std::to_string(id)}, {"name", name}, {"kind", "system"}, {"source", "loaded_galaxy_catalog"}};
        if (levels && index < levels->Count())
          row["level"] = (*levels)[index];
        AddAgentRow(std::move(row));
      }
      if (std::chrono::steady_clock::now() >= until)
        return;
    }
  } else if (operation == "hostiles") {
    auto* iterator = agent_capture.iterator.Get<il2cpp::Enumerator>();
    while (iterator && iterator->MoveNext()) {
      auto* object = iterator->Current();
      auto* fleet  = object ? object->As<FleetDeployedData>() : nullptr;
      if (fleet && fleet->FleetType() == DeployedFleetType::Marauder && !fleet->IsDestroyed()) {
        auto* address = fleet->address();
        auto* user    = reinterpret_cast<SearchFleet*>(fleet)->User();
        auto  name    = user ? BattleEnemyName(user->locaId()) : std::string{};
        if (name.empty()) {
          auto* hull = fleet->Hull();
          name       = hull ? il2cpp::ToUtf8(hull->name()) : std::string{};
        }
        if (address && !name.empty())
          AddAgentRow({{"id", std::to_string(fleet->Id())},
                       {"name", name},
                       {"kind", "hostile"},
                       {"level", fleet->Level()},
                       {"system_id", std::to_string(address->System())},
                       {"galaxy_id", std::to_string(address->Galaxy())},
                       {"source", "mod_observation"}});
      }
      if (std::chrono::steady_clock::now() >= until)
        return;
    }
  }
  const auto next = agent_capture.filter.offset + static_cast<int32_t>(agent_capture.rows.size());
  CompleteAgentRead(
      {{"available", agent_capture.available},
       {"results", std::move(agent_capture.rows)},
       {"total", agent_capture.matched},
       {"offset", agent_capture.filter.offset},
       {"next_offset", next < agent_capture.matched ? AgentJson(next) : AgentJson(nullptr)},
       {"coverage", operation == "hostiles"
                        ? "Fresh loaded-hostile observations only. Targets may move; unloaded systems are unavailable."
                        : "Loaded galaxy catalog, not live spawn evidence."}});
  EndAgentCapture();
}

void AgentNetwork(std::string base, SyncTargetConfig target, std::string player, std::string question, uint64_t epoch)
{
  auto&     state = ModAgent();
  AgentJson identity{{"player_id", player},
                     {"client_session", std::to_string(AgentNow()) + ":" + std::to_string(epoch)}};
  auto      active = [&] {
    std::lock_guard lock(state.mutex);
    return state.epoch == epoch && state.status.busy;
  };
  auto post = [&](const char* path, const AgentJson& body) {
    auto session = data_sync::NewTargetSession(target);
    session->SetUrl(cpr::Url{base + path});
    session->SetTimeout(cpr::Timeout{7000});
    session->SetRedirect(cpr::Redirect{false});
    session->SetBody(cpr::Body{body.dump(-1, ' ', false, AgentJson::error_handler_t::replace)});
    const auto response = session->Post();
    auto       json     = AgentJson::parse(response.text, nullptr, false);
    if (response.status_code < 200 || response.status_code >= 300 || !json.is_object())
      throw std::runtime_error("Agent connection returned HTTP " + std::to_string(response.status_code));
    return json;
  };
  GameSearchStatus outcome;
  try {
    auto begin          = identity;
    begin["question"]   = question;
    identity["run_id"]  = post("/ai/mod-agent/start", begin).at("run_id");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(125);
    while (active() && std::chrono::steady_clock::now() < deadline) {
      auto reply = post("/ai/mod-agent/poll", identity);
      if (reply.value("status", std::string{}) == "completed") {
        outcome.response = reply.value("response", AgentJson::object());
        break;
      }
      if (reply.value("status", std::string{}) == "cancelled")
        throw std::runtime_error("Agent conversation cancelled");
      if (reply.contains("request") && reply["request"].is_object()) {
        const auto&      request = reply["request"];
        AgentRead        task{request.at("call_id").get<std::string>(), request.at("operation").get<std::string>(),
                              request.at("arguments")};
        std::unique_lock lock(state.mutex);
        if (state.epoch != epoch)
          break;
        state.status.progress = "Reading game: " + task.operation;
        state.task            = task;
        state.result.reset();
        state.wake.wait_for(lock, std::chrono::seconds(12),
                            [&] { return state.epoch != epoch || state.result.has_value(); });
        if (state.epoch != epoch)
          break;
        auto result = state.result.value_or(AgentJson{{"available", false}, {"error", "game_thread_read_timeout"}});
        state.task.reset();
        state.result.reset();
        state.status.progress = "Agent is reviewing the result";
        lock.unlock();
        auto payload       = identity;
        payload["call_id"] = task.id;
        payload["result"]  = std::move(result);
        post("/ai/mod-agent/result", payload);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (outcome.response.is_null()) {
      post("/ai/mod-agent/cancel", identity);
      outcome.error = "Agent conversation ended or timed out";
    }
  } catch (const std::exception& error) {
    outcome.error = error.what();
  }
  std::lock_guard lock(state.mutex);
  if (state.epoch == epoch) {
    state.status = std::move(outcome);
    state.task.reset();
    state.result.reset();
  }
}
void GameSearchFrame()
{
  if (agent_game_generation != data_sync::SessionGeneration()) {
    ResetModAgent();
    agent_game_generation = data_sync::SessionGeneration();
  }
  if (!Config::Get().control.game_search) {
    CancelGameSearch();
    if (!agent_capture.call_id.empty())
      EndAgentCapture();
    return;
  }
  auto&       state = ModAgent();
  std::string question;
  uint64_t    epoch;
  {
    std::lock_guard lock(state.mutex);
    question = std::exchange(state.question, {});
    epoch    = state.epoch;
  }
  if (!question.empty()) {
    auto*      manager = UserProfileManager::Existing();
    auto*      profile = manager ? manager->GetLocalUserProfile() : nullptr;
    const auto player  = profile ? il2cpp::ToUtf8(profile->UserId()) : std::string{};
    const auto sync    = Config::Sync::Get();
    const auto found   = sync->targets.find(Config::Get().control.website_sync_target);
    const auto base    = found != sync->targets.end() ? WebsiteApiBase(found->second.url) : std::nullopt;
    if (player.empty() || !base || found->second.token.empty() || !found->second.verify_ssl) {
      std::lock_guard lock(state.mutex);
      state.status = {false, "Logged-in player and verified website target/token are required", nullptr};
    } else
      std::thread(AgentNetwork, *base, found->second, player, std::move(question), epoch).detach();
  }
  AgentCaptureFrame();
}
} // namespace

bool RequestGameSearch(std::string question)
{
  auto&           state = ModAgent();
  std::lock_guard lock(state.mutex);
  if (state.status.busy || question.empty() || question.size() > 500)
    return false;
  ++state.epoch;
  state.status   = {true, {}, nullptr, "Connecting to local agent"};
  state.question = std::move(question);
  return true;
}
void CancelGameSearch()
{
  auto&           state = ModAgent();
  std::lock_guard lock(state.mutex);
  if (!state.status.busy)
    return;
  ++state.epoch;
  state.question.clear();
  state.task.reset();
  state.result.reset();
  state.status = {false, "Cancelled", nullptr};
  state.wake.notify_all();
}
GameSearchStatus GetGameSearchStatus()
{
  auto&           state = ModAgent();
  std::lock_guard lock(state.mutex);
  return state.status;
}
const Feature kGameSearch{"GameSearch", &Config::Patches::personalhooks, nullptr, GameSearchFrame, ResetModAgent};
