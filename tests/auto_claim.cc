#include "features/auto_claim_logic.h"

#include <iostream>
#include <stdexcept>

namespace
{
void Check(bool value, const char* message)
{
  if (!value)
    throw std::runtime_error(message);
}

auto_claim::Reward FreeReward(int64_t id = 123)
{
  return {.id                     = id,
          .claimed_index          = -1,
          .eligible_category      = true,
          .registered             = true,
          .can_claim              = true,
          .reward_claimable       = true,
          .cost_verified_empty    = true,
          .premium_verified_false = true,
          .automatic              = false,
          .faction_allowed        = true};
}
} // namespace

int main()
{
  try {
    using namespace auto_claim;
    using namespace std::chrono_literals;
    Completion completion;
    completion.Arm(1);
    completion.Notify(2, 1);
    Check(completion.Status() == 0, "other native callbacks are ignored");
    completion.Notify(1, 1);
    Check(completion.Status() == 1, "matching native callback completes");
    completion.Notify(1, 2);
    completion.Notify(1, 1);
    Check(completion.Status() == 2, "native failure cannot be overwritten by success");
    completion.Arm(2);
    completion.Notify(1, 1);
    Check(completion.Status() == 0, "previous claim cannot settle the next request");
    completion.Arm(0);
    completion.Notify(2, 1);
    Check(completion.Status() == 0, "session reset rejects late callbacks");
    Check(!Eligible({}), "unknown metadata must not be claimable");
    const auto reward = FreeReward();
    Check(Eligible(reward), "known free earned reward is eligible");
    for (auto member : {&Reward::eligible_category, &Reward::registered, &Reward::can_claim, &Reward::reward_claimable,
                        &Reward::cost_verified_empty, &Reward::premium_verified_false, &Reward::faction_allowed}) {
      auto blocked    = reward;
      blocked.*member = false;
      Check(!Eligible(blocked), "every positive safety condition is mandatory");
    }
    auto blocked      = reward;
    blocked.automatic = true;
    Check(!Eligible(blocked), "leave server-auto-rewarded events alone");
    blocked    = reward;
    blocked.id = 0;
    Check(!Eligible(blocked), "missing reward identity is not eligible");

    Queue             queue;
    const Queue::Time start{};
    Check(!queue.Start(reward, start), "default off");
    queue.Enable(true);
    Check(queue.Start(reward, start), "enabled claims start");
    Check(!queue.Start(FreeReward(456), start + 1s), "one in-flight request across all categories");
    Check(queue.Observe(false, false, start + 29s) == Queue::Result::kWaiting, "wait for native confirmation");
    Check(queue.Observe(true, false, start + 29s) == Queue::Result::kConfirmed, "native success confirms");
    Check(!queue.Start(FreeReward(456), start + 30s), "space successful requests out");
    Check(!queue.Start(reward, start + 31s), "stale cached reward cannot repeat");
    auto next_tier          = reward;
    next_tier.claimed_index = 0;
    Check(queue.Start(next_tier, start + 31s), "new earned milestone may be claimed");
    Check(queue.Observe(false, true, start + 32s) == Queue::Result::kPaused, "rejection pauses queue");
    Check(!queue.Start(FreeReward(456), start + 100s), "never silently retry after an error");
    queue.Enable(false);
    queue.Enable(true);
    Check(!queue.Start(next_tier, start + 100s), "off/on does not retry an uncertain reward");
    Check(queue.Start(FreeReward(456), start + 100s), "explicit resume permits other rewards");
    Check(queue.Observe(false, false, start + 130s) == Queue::Result::kPaused, "timeout pauses queue");
    Check(queue.Observe(true, false, start + 131s) == Queue::Result::kWaiting, "late result cannot restart queue");
    queue = {};
    queue.Enable(true);
    Check(queue.Start(reward, start), "a new game session has independent identities");
    queue.Enable(false);
    Check(queue.Observe(true, false, start + 1s) == Queue::Result::kConfirmed, "disable still drains in-flight result");
    Check(!queue.Start(FreeReward(456), start + 4s), "disabled means no further claims");
    queue.Enable(true);
    Check(queue.Start(FreeReward(456), start + 4s), "re-enable after settlement");
    Check(queue.Observe(true, true, start + 5s) == Queue::Result::kPaused, "error wins over ambiguous success");
    std::cout
        << "Free reward eligibility, pacing, duplicate protection, disable, rejection and timeout checks passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
