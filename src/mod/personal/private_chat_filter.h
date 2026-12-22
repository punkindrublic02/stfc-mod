#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct PrivateChatEntry {
  uint64_t sequence = 0;
  std::string sender_id;
  std::string sender_name;
  std::string text;
};

struct PrivateChatStatus {
  bool enabled = false;
  bool allow_alliance = true;
  bool auto_block = false;
  bool dispatch_hook = false;
  bool block_available = false;
  bool storage_error = false;
  bool roster_ready = false;
  std::string account_id;
  std::string last_action;
  size_t member_count = 0;
  std::vector<std::string> approved;
  std::vector<PrivateChatEntry> filtered;
};

void ConfigurePrivateChatFilter(bool enabled, bool allow_alliance, bool auto_block,
                                const std::string& approved_ids, const std::string& path);
void SetPrivateChatIdentity(const std::string& account_id, int64_t alliance_id);
void SetPrivateChatRoster(int64_t alliance_id, const std::vector<std::string>& members);
bool FilterPrivateChatMessage(bool is_private, bool is_admin, const std::string& sender,
                              const std::string& name, const std::string& message_id,
                              const std::string& text);
PrivateChatStatus GetPrivateChatStatus();
void SetPrivateChatOptions(bool enabled, bool allow_alliance, bool auto_block);
void ApprovePrivateChatSender(const std::string& id);
void RemovePrivateChatApproval(const std::string& id);
void ClearFilteredPrivateChat();
void ResetPrivateChatSession();
void QueuePrivateChatBlock(const std::string& id);
std::string TakePrivateChatBlock();
void SetPrivateChatHookStatus(bool dispatch, bool block);
void SetPrivateChatActionStatus(const std::string& message);
