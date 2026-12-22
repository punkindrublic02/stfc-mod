#pragma once

#include <string>
#include <unordered_set>

struct PrivateChatPolicy {
  bool enabled = false;
  bool allow_alliance = true;
  bool auto_block = false;
  std::string account_id;
  std::unordered_set<std::string> approved;
  std::unordered_set<std::string> members;

  bool Allows(bool is_private, bool is_admin, const std::string& sender) const
  {
    if (!enabled || !is_private || is_admin || account_id.empty()) return true;
    if (sender.empty()) return false;
    return sender == account_id || approved.contains(sender)
        || (allow_alliance && members.contains(sender));
  }
};
