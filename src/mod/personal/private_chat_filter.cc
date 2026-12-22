#include "private_chat_filter.h"
#include "private_chat_policy.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <sstream>
#if _WIN32
#include <windows.h>
#endif

namespace {
std::mutex mutex;
PrivateChatPolicy policy;
PrivateChatPolicy defaults;
PrivateChatStatus status;
std::string storage_path;
std::unordered_set<std::string> configured_ids;
nlohmann::json accounts = nlohmann::json::object();
int64_t current_alliance = 0;
uint64_t next_sequence = 0;
std::deque<std::string> recent_ids;
std::deque<std::string> pending_blocks;
std::unordered_set<std::string> requested_blocks;
auto last_block = std::chrono::steady_clock::time_point{};

std::string Trim(std::string id)
{
  auto first = id.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  return id.substr(first, id.find_last_not_of(" \t\r\n") - first + 1);
}

// Caller holds mutex. Quarantined text stays in memory and is never uploaded.
void Save()
{
  if (policy.account_id.empty()) return;
  accounts[policy.account_id] = {{"approved", policy.approved}, {"enabled", policy.enabled},
      {"allow_alliance", policy.allow_alliance}, {"auto_block", policy.auto_block}};
  try {
    auto temporary = storage_path + ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file << nlohmann::json{{"version", 1}, {"accounts", accounts}}.dump(2);
    file.close();
    // Keep the previous version and replace the file atomically where supported.
    auto backup = storage_path + ".bak";
    if (std::filesystem::exists(storage_path)) {
      std::filesystem::copy_file(storage_path, backup, std::filesystem::copy_options::overwrite_existing);
    }
#if _WIN32
    if (!MoveFileExW(std::filesystem::path(temporary).c_str(), std::filesystem::path(storage_path).c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
      throw std::runtime_error("approval file replacement failed");
#else
    std::filesystem::rename(temporary, storage_path);
#endif
    status.storage_error = false;
  } catch (const std::exception& e) {
    status.storage_error = true;
    spdlog::error("[PM Filter] Unable to save approvals: {}", e.what());
  }
}

void EnqueueBlock(const std::string& id)
{
  if (id.empty() || id == policy.account_id || policy.account_id.empty() || !status.block_available) return;
  if (pending_blocks.size() < 256 && requested_blocks.size() < 2048 && requested_blocks.insert(id).second)
    pending_blocks.push_back(id);
}
}

void ConfigurePrivateChatFilter(bool enabled, bool alliance, bool block, const std::string& ids,
                                const std::string& path)
{
  std::lock_guard lock(mutex);
  policy.enabled = enabled;
  policy.allow_alliance = alliance;
  policy.auto_block = block;
  policy.account_id.clear();
  defaults = policy;
  storage_path = path;
  configured_ids.clear();
  accounts = nlohmann::json::object();
  std::istringstream stream(ids);
  for (std::string id; std::getline(stream, id, ',');) {
    id = Trim(id);
    if (!id.empty()) configured_ids.insert(id);
  }
  try {
    std::ifstream file(storage_path);
    if (!file && std::filesystem::exists(storage_path + ".bak")) file.open(storage_path + ".bak");
    if (file) {
      auto doc = nlohmann::json::parse(file);
      if (doc.value("version", 0) != 1 || !doc.at("accounts").is_object())
        throw std::runtime_error("unsupported approval file");
      accounts = doc.at("accounts");
    }
  } catch (const std::exception& e) {
    status.storage_error = true;
    spdlog::error("[PM Filter] Unable to load approvals: {}", e.what());
  }
}

void SetPrivateChatIdentity(const std::string& id, int64_t alliance)
{
  if (id.empty()) return;
  std::lock_guard lock(mutex);
  if (policy.account_id != id) {
    policy.enabled = defaults.enabled;
    policy.allow_alliance = defaults.allow_alliance;
    policy.auto_block = defaults.auto_block;
    policy.account_id = id;
    policy.approved = configured_ids;
    policy.members.clear();
    status.filtered.clear();
    status.roster_ready = false;
    status.last_action.clear();
    recent_ids.clear();
    pending_blocks.clear();
    requested_blocks.clear();
    if (accounts.contains(id)) {
      try {
        const auto& saved = accounts.at(id);
        policy.approved.clear();
        for (const auto& approved : saved.at("approved").get<std::vector<std::string>>())
          if (!approved.empty()) policy.approved.insert(approved);
        policy.enabled = saved.value("enabled", policy.enabled);
        policy.allow_alliance = saved.value("allow_alliance", policy.allow_alliance);
        policy.auto_block = saved.value("auto_block", policy.auto_block);
      } catch (const std::exception&) { status.storage_error = true; }
    }
    current_alliance = alliance;
  }
  if (current_alliance != alliance) {
    current_alliance = alliance;
    policy.members.clear();
    pending_blocks.clear();
    status.roster_ready = false;
  }
}

void SetPrivateChatRoster(int64_t alliance, const std::vector<std::string>& members)
{
  std::lock_guard lock(mutex);
  if (alliance <= 0 || alliance != current_alliance) return;
  policy.members = {members.begin(), members.end()};
  policy.members.erase("");
  status.roster_ready = true;
}

bool FilterPrivateChatMessage(bool is_private, bool admin, const std::string& sender,
                              const std::string& name, const std::string& message_id, const std::string& text)
{
  std::lock_guard lock(mutex);
  if (policy.Allows(is_private, admin, sender)) return false;
  const auto key = !message_id.empty() ? message_id : sender + "|" + text;
  if (std::find(recent_ids.begin(), recent_ids.end(), key) == recent_ids.end()) {
    recent_ids.push_back(key);
    if (recent_ids.size() > 512) recent_ids.pop_front();
    status.filtered.push_back({++next_sequence, sender, name.substr(0, 256), text.substr(0, 4096)});
    if (status.filtered.size() > 200) status.filtered.erase(status.filtered.begin());
  }
  if (policy.auto_block && (!policy.allow_alliance || status.roster_ready)) EnqueueBlock(sender);
  return true;
}

PrivateChatStatus GetPrivateChatStatus()
{
  std::lock_guard lock(mutex);
  auto result = status;
  result.enabled = policy.enabled;
  result.allow_alliance = policy.allow_alliance;
  result.auto_block = policy.auto_block;
  result.account_id = policy.account_id;
  result.member_count = policy.members.size();
  result.approved = {policy.approved.begin(), policy.approved.end()};
  std::sort(result.approved.begin(), result.approved.end());
  return result;
}

void SetPrivateChatOptions(bool enabled, bool alliance, bool block)
{
  std::lock_guard lock(mutex);
  policy.enabled = enabled;
  policy.allow_alliance = alliance;
  policy.auto_block = block;
  pending_blocks.clear();
  Save();
}

void ApprovePrivateChatSender(const std::string& raw)
{
  auto id = Trim(raw);
  if (id.empty() || id.size() > 256) return;
  std::lock_guard lock(mutex);
  policy.approved.insert(id);
  std::erase(pending_blocks, id);
  Save();
}

void RemovePrivateChatApproval(const std::string& id)
{
  std::lock_guard lock(mutex);
  policy.approved.erase(id);
  Save();
}

void ClearFilteredPrivateChat()
{
  std::lock_guard lock(mutex);
  status.filtered.clear();
}

void QueuePrivateChatBlock(const std::string& id)
{
  std::lock_guard lock(mutex);
  EnqueueBlock(id);
}

std::string TakePrivateChatBlock()
{
  std::lock_guard lock(mutex);
  auto now = std::chrono::steady_clock::now();
  if (now - last_block < std::chrono::seconds(5) || (policy.allow_alliance && !status.roster_ready)) return {};
  while (!pending_blocks.empty()) {
    auto id = std::move(pending_blocks.front());
    pending_blocks.pop_front();
    if (policy.Allows(true, false, id)) continue;
    last_block = now;
    return id;
  }
  return {};
}

void SetPrivateChatHookStatus(bool dispatch, bool block)
{
  std::lock_guard lock(mutex);
  status.dispatch_hook = dispatch;
  status.block_available = block;
}

void ResetPrivateChatSession()
{
  std::lock_guard lock(mutex);
  policy.account_id.clear();
  policy.members.clear();
  status.filtered.clear();
  status.roster_ready = false;
  recent_ids.clear();
  pending_blocks.clear();
  requested_blocks.clear();
}

void SetPrivateChatActionStatus(const std::string& message)
{
  std::lock_guard lock(mutex);
  status.last_action = message;
}
