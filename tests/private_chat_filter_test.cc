#include "personal/private_chat_filter.h"
#include "personal/private_chat_policy.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <chrono>

static void Check(bool condition, const char* message)
{
  if (!condition) throw std::runtime_error(message);
}

int main()
{
  const auto path = (std::filesystem::temp_directory_path() /
      ("stfc-pm-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json")).string();
  try {
    PrivateChatPolicy p;
    p.enabled = true;
    Check(p.Allows(true, false, "stranger"), "startup must remain usable until identity is available");
    p.account_id = "self";
    p.approved.insert("friend");
    p.members.insert("ally");
    Check(p.Allows(true, false, "self"), "must retain outgoing PM echoes");
    Check(p.Allows(true, false, "friend"), "must allow stable approved IDs");
    Check(p.Allows(true, false, "ally"), "must allow alliance member IDs");
    Check(!p.Allows(true, false, "stranger"), "must quarantine strangers");
    Check(!p.Allows(true, false, ""), "missing sender must not bypass filter");
    Check(p.Allows(false, false, "stranger"), "must preserve other chat channels");
    Check(p.Allows(true, true, "admin"), "must preserve game notices");
    p.allow_alliance = false;
    Check(!p.Allows(true, false, "ally"), "approved-only mode must not trust alliance implicitly");

    ConfigurePrivateChatFilter(true, true, false, " seed , ", path);
    SetPrivateChatHookStatus(true, true);
    SetPrivateChatIdentity("account-a", 100);
    SetPrivateChatRoster(100, {"ally"});
    Check(!FilterPrivateChatMessage(true, false, "ally", "Ally", "1", "hello"), "roster exemption failed");
    Check(FilterPrivateChatMessage(true, false, "spam", "Ally", "2", "private-test-secret"), "display-name spoof bypass");
    Check(FilterPrivateChatMessage(true, false, "spam", "Ally", "2", "private-test-secret"), "duplicate must stay suppressed");
    Check(GetPrivateChatStatus().filtered.size() == 1, "multiple hooks must not duplicate review rows");
    QueuePrivateChatBlock("spam");
    ApprovePrivateChatSender("spam");
    Check(TakePrivateChatBlock().empty(), "approval must cancel pending game block");
    Check(!FilterPrivateChatMessage(true, false, "spam", "renamed", "3", "hello"), "approval must follow ID across renames");
    SetPrivateChatIdentity("account-a", 200);
    Check(FilterPrivateChatMessage(true, false, "ally", "Ally", "4", "hello"), "alliance change must clear old roster");
    SetPrivateChatRoster(100, {"ally"});
    Check(!GetPrivateChatStatus().roster_ready, "stale roster must not be accepted");
    SetPrivateChatOptions(false, false, false);
    SetPrivateChatIdentity("account-b", 100);
    Check(GetPrivateChatStatus().enabled, "account-b must use configured defaults, not account-a settings");
    Check(FilterPrivateChatMessage(true, false, "spam", "Spammer", "5", "hello"), "approvals must not leak across accounts");
    SetPrivateChatOptions(true, true, true);
    FilterPrivateChatMessage(true, false, "not-yet-verified", "Maybe ally", "pending-roster", "hello");
    Check(TakePrivateChatBlock().empty(), "automatic game blocking must pause until the alliance roster is ready");
    SetPrivateChatRoster(100, {"ally"});
    FilterPrivateChatMessage(true, false, "spam", "Spammer", "5", "hello");
    Check(TakePrivateChatBlock() == "spam", "auto-block must enqueue unapproved IDs");
    FilterPrivateChatMessage(true, false, "other-spam", "Spammer", "next", "hello");
    Check(TakePrivateChatBlock().empty(), "game block requests must be rate limited");
    SetPrivateChatOptions(true, true, false);
    for (int i = 0; i < 240; ++i)
      FilterPrivateChatMessage(true, false, "other", "Other", "m" + std::to_string(i), "hello");
    Check(GetPrivateChatStatus().filtered.size() == 200, "review history must stay bounded");
    ApprovePrivateChatSender("b-friend");
    ConfigurePrivateChatFilter(true, true, false, "seed", path);
    SetPrivateChatIdentity("account-a", 100);
    Check(!GetPrivateChatStatus().enabled, "account settings must survive reload");
    SetPrivateChatOptions(true, false, false);
    Check(!FilterPrivateChatMessage(true, false, "spam", "New name", "6", "hello"), "saved approvals must survive reload");
    std::ifstream saved(path);
    std::string contents((std::istreambuf_iterator<char>(saved)), {});
    saved.close();
    Check(contents.find("private-test-secret") == std::string::npos, "quarantined text must not be persisted");
    RemovePrivateChatApproval("spam");
    Check(!GetPrivateChatStatus().storage_error, "approval removal must persist successfully");
    Check(FilterPrivateChatMessage(true, false, "spam", "New name", "7", "hello"), "revocation must take immediate effect");
    ClearFilteredPrivateChat();
    Check(GetPrivateChatStatus().filtered.empty(), "clear review list failed");
    RemovePrivateChatApproval("seed");
    ConfigurePrivateChatFilter(true, true, false, "seed", path);
    SetPrivateChatIdentity("account-a", 100);
    Check(FilterPrivateChatMessage(true, false, "seed", "Seed", "8", "hello"), "removed configured seed must not reappear after reload");
    ResetPrivateChatSession();
    Check(GetPrivateChatStatus().account_id.empty() && GetPrivateChatStatus().filtered.empty(),
          "logout must clear account identity and private review");
    Check(TakePrivateChatBlock().empty(), "logout must clear pending blocks");
    std::cout << "Private chat policy, account isolation, persistence, roster and quarantine tests passed\n";
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
  std::filesystem::remove(path);
  std::filesystem::remove(path + ".bak");
  return 0;
}
