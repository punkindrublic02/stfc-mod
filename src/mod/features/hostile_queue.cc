// [control].hostile_queue_t_click: one finite, paced native artifact queue from Ctrl-T + left click.

#include "config.h"
#include "features/features.h"
#include "features/hostile_queue_logic.h"

#include "game/navigation.h"
#include "game/queues.h"
#include "game/viewers.h"

#include <il2cpp/hook.h>
#include <spdlog/spdlog.h>
#include <unity/input.h>
#include <unity/tracker.h>
#include <unity/ui.h>

#include <chrono>
#include <vector>

namespace
{
hostile_queue::PacedBatch       hostile_batch;
hostile_queue::PendingSelection hostile_pending;
hostile_queue::MouseGesture     hostile_mouse;
hostile_queue::ClickSelection   hostile_click;

int64_t HostileMilliseconds()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

void CancelHostileBatch(const char* reason)
{
  if (hostile_batch.Active())
    spdlog::info("[HostileQueueSelection] Cancelled after {}/{} additions: {}", hostile_batch.cursor,
                 hostile_batch.ids.size(), reason);
  hostile_batch.Cancel();
}

void ResetHostileQueueSelection()
{
  hostile_batch.Cancel();
  hostile_pending.Cancel();
  hostile_click.End();
  hostile_mouse = {};
}

bool HostileSameAddress(NodeAddress* address, const hostile_queue::Target& seed)
{
  return address && address->Galaxy() == seed.galaxy && address->System() == seed.system
         && address->Instance() == seed.instance;
}

hostile_queue::Target HostileSnapshot(FleetDeployedData* fleet, ActionQueueManager* queue)
{
  hostile_queue::Target target;
  if (!fleet || !queue || fleet->FleetType() != DeployedFleetType::Marauder)
    return target;
  auto* hull = fleet->Hull();
  if (!hull || static_cast<int32_t>(hull->Type()) < 0 || static_cast<int32_t>(hull->Type()) > 3 || fleet->IsDestroyed()
      || fleet->CurrentlyBattling() || fleet->IsInActionQueue() || fleet->BlockFromQueue()
      || !queue->IsTargetValid(fleet))
    return target;
  auto* address = fleet->address();
  if (!address)
    return target;
  const auto position = fleet->SystemPosition();
  target.id           = fleet->Id();
  target.hull         = fleet->HullId();
  target.level        = fleet->Level();
  target.galaxy       = address->Galaxy();
  target.system       = address->System();
  target.instance     = address->Instance();
  target.x            = position.x;
  target.y            = position.y;
  target.z            = position.z;
  target.eligible     = true;
  return target;
}

FleetPlayerData* HostileSelectedShip()
{
  auto* manager = FleetsManager::Instance();
  return manager ? manager->GetSelectedFleetData() : nullptr;
}

void ScheduleHostileBatch(FleetPlayerData* player, QueueableActionCountContext* context, int64_t target_id)
{
  auto* queue      = ActionQueueManager::Instance();
  auto* deployment = DeploymentManager::Instance();
  if (!queue || !deployment || !context->CountUnlocked())
    return;
  const auto capacity = context->GetMaxPossibleCount();
  const auto count    = queue->GetActionQueueCount(player);
  int32_t    reason   = 0;
  if (capacity <= 0 || count < 0 || count >= capacity || queue->GetActionQueueState(player, reason) != 2)
    return;
  const auto clicked = HostileSnapshot(deployment->GetDeployedFleet(target_id), queue);
  auto*      own     = deployment->GetDeployedFleet(player->Id());
  if (!hostile_queue::Eligible(clicked) || !own || !HostileSameAddress(own->address(), clicked))
    return;

  // Scope 1 is NonLocalPlayer. Snapshot once; never search for replacements or refill.
  auto* enumerable = deployment->GetDeployedFleets(1);
  auto* enumerator = enumerable ? enumerable->GetEnumerator() : nullptr;
  if (!enumerator)
    return;
  struct HostileEnumeratorScope {
    il2cpp::Enumerator* value;
    ~HostileEnumeratorScope()
    {
      if (auto* disposable = value->As<il2cpp::Disposable>())
        disposable->Dispose();
    }
  } scope{enumerator};
  const auto                         started = HostileMilliseconds();
  std::vector<hostile_queue::Target> candidates;
  while (enumerator->MoveNext()) {
    if (HostileMilliseconds() - started > 100) {
      spdlog::warn("[HostileQueueSelection] Snapshot exceeded 100 ms; no targets added");
      return;
    }
    auto* object = enumerator->Current();
    candidates.push_back(HostileSnapshot(object ? object->As<FleetDeployedData>() : nullptr, queue));
  }
  auto ids = hostile_queue::Select(clicked, candidates, capacity, count);
  if (hostile_batch.Start(player->Id(), clicked, std::move(ids), capacity, count, HostileMilliseconds()))
    spdlog::info("[HostileQueueSelection] Scheduled {} targets for ship {} (queue {}/{}, interval {} ms)",
                 hostile_batch.ids.size(), player->Id(), count, capacity, hostile_queue::PacedBatch::IntervalMs);
}

void ProcessHostilePending()
{
  if (!hostile_pending.Active())
    return;
  auto* player = HostileSelectedShip();
  if (!hostile_pending.IsCurrent(player ? player->Id() : 0, HostileMilliseconds())) {
    spdlog::info("[HostileQueueSelection] Preview timed out or selected ship changed");
    return;
  }
  for (auto* widget : unity::Instances<PreScanTargetWidget>()) {
    if (!widget->isActiveAndEnabled())
      continue;
    auto* battle  = widget->battleTargetData();
    auto* target  = battle ? battle->TargetFleetDeployedData() : nullptr;
    auto* context = widget->cachedActionCountContext();
    if (!target || target->Id() != hostile_pending.target || !context || !context->IsValid())
      continue;
    auto* context_player = context->FleetPlayerData();
    if (!context_player || context_player->Id() != player->Id())
      continue;
    ScheduleHostileBatch(player, context, hostile_pending.Take());
    return;
  }
}

void ProcessHostileBatch()
{
  const auto tick = hostile_batch.Tick(HostileMilliseconds());
  if (tick == hostile_queue::BatchTick::kExpired) {
    spdlog::info("[HostileQueueSelection] Stale batch cancelled; no replay");
    return;
  }
  if (tick == hostile_queue::BatchTick::kInactive)
    return;
  auto* player = HostileSelectedShip();
  if (!player || player->Id() != hostile_batch.player) {
    CancelHostileBatch("selected ship changed");
    return;
  }
  if (tick == hostile_queue::BatchTick::kWaiting)
    return;
  auto*   queue      = ActionQueueManager::Instance();
  auto*   deployment = DeploymentManager::Instance();
  int32_t reason     = 0;
  if (!queue || !deployment || queue->GetActionQueueState(player, reason) != 2 || queue->IsQueueFull(player)) {
    CancelHostileBatch("native queue unavailable or full");
    return;
  }
  const auto seed = hostile_batch.seed;
  auto*      own  = deployment->GetDeployedFleet(player->Id());
  if (!own || !HostileSameAddress(own->address(), seed)) {
    CancelHostileBatch("ship left original system/instance");
    return;
  }
  const auto id   = hostile_batch.Next();
  const auto live = HostileSnapshot(deployment->GetDeployedFleet(id), queue);
  if (!hostile_queue::Eligible(live) || live.hull != seed.hull || live.level != seed.level || live.galaxy != seed.galaxy
      || live.system != seed.system || live.instance != seed.instance) {
    CancelHostileBatch("next target no longer valid; no replacement search");
    return;
  }
  const auto before = queue->GetActionQueueCount(player);
  if (before < 0 || before >= hostile_batch.capacity) {
    CancelHostileBatch("original capacity reached");
    return;
  }
  queue->AddActionToQueue(id);
  // ClearQueue can run reentrantly during the native call.
  if (!hostile_batch.Active() || hostile_batch.Next() != id)
    return;
  if (queue->GetActionQueueCount(player) != before + 1) {
    CancelHostileBatch("native addition not locally confirmed; no retry");
    return;
  }
  hostile_batch.Confirm(HostileMilliseconds());
  spdlog::debug("[HostileQueueSelection] Added {}/{} target={}", hostile_batch.cursor, hostile_batch.ids.size(), id);
  if (!hostile_batch.Active())
    spdlog::info("[HostileQueueSelection] Finite batch complete; no refill");
}

void NavigationManager_OnPOIClick_HostileHook(auto original, NavigationManager* _this, POI* poi)
{
  original(_this, poi);
  if (!hostile_click.Active() || !Config::Get().control.hostile_queue_t_click)
    return;
  const bool fleet = poi && poi->InteractableType() == 5;
  const auto id    = fleet ? poi->ID() : 0;
  if (!hostile_click.Take(id, fleet))
    return;
  auto* player = HostileSelectedShip();
  auto* ui     = _this->NavigationInteractionUIViewController();
  if (!player || player->Id() <= 0 || !ui || !ui->CanSelectPOI())
    return;
  hostile_pending.Start(id, player->Id(), HostileMilliseconds());
  // The map hit-test alone does not bind the combat preview and its per-ship capacity.
  ui->SelectPOI(poi);
}

void ActionQueueManager_ClearQueue_HostileHook(auto original, ActionQueueManager* _this, FleetPlayerData* player)
{
  CancelHostileBatch("native queue cleared");
  hostile_pending.Cancel();
  original(_this, player);
}

void HostileQueueFrame()
{
  if (!Config::Get().control.hostile_queue_t_click || Hub::CurrentSection() != SectionID::Navigation_System) {
    CancelHostileBatch("disabled or navigation screen changed");
    hostile_pending.Cancel();
    hostile_mouse = {};
    return;
  }
  const bool down   = unity::Input::GetMouseButtonDown(0);
  const bool escape = unity::Key::Pressed(unity::KeyCode::Escape);
  if (hostile_queue::CancelForInput(escape, unity::Input::GetMouseButtonDown(1))) {
    CancelHostileBatch(escape ? "Escape" : "right mouse button");
    hostile_pending.Cancel();
    hostile_mouse = {};
    return;
  }
  ProcessHostileBatch();
  ProcessHostilePending();
  const bool chord   = hostile_queue::IsSelectionGesture(unity::Key::Pressed(unity::KeyCode::T),
                                                         unity::Key::Pressed(unity::KeyCode::LeftControl),
                                                         unity::Key::Pressed(unity::KeyCode::RightControl), true);
  auto*      events  = chord ? unity::EventSystem::current() : nullptr;
  const bool allowed = chord && !unity::Key::Pressed(unity::KeyCode::Escape) && !unity::Input::GetMouseButton(1)
                       && !unity::Key::IsInputFocused() && events && !events->IsPointerOverGameObject();
  const auto point   = chord ? unity::Input::mousePosition() : unity::Vector3{};
  if (!hostile_mouse.Update(down, unity::Input::GetMouseButtonUp(0), chord, allowed, point.x, point.y))
    return;
  auto* section    = NavigationSectionManager::Instance();
  auto* navigation = section ? section->NavigationManager() : nullptr;
  if (!navigation)
    return;
  // Ordinary left clicks may dismiss a preview or use its buttons. Only a completed new queue gesture replaces it.
  CancelHostileBatch("new Ctrl-T-click request");
  hostile_pending.Cancel();
  struct HostileClickScope {
    HostileClickScope()
    { hostile_click.Begin(); }
    ~HostileClickScope()
    { hostile_click.End(); }
  } scope;
  navigation->SelectPoisAt({point.x, point.y}, nullptr);
  ProcessHostilePending();
}

bool InstallHostileQueueSelection()
{
  // Missing negative predicates would otherwise read as false and permit an unsafe native addition.
  using Fleet = FleetDeployedData::Class;
  if (!Fleet::HasProperty<"IsDestroyed", bool>() || !Fleet::HasProperty<"CurrentlyBattling", bool>()
      || !Fleet::HasProperty<"IsInActionQueue", bool>() || !Fleet::HasProperty<"BlockFromQueue", bool>()) {
    spdlog::warn("[HostileQueueSelection] Required target exclusion predicates unavailable; disabled");
    return false;
  }
  il2cpp::HookSet hooks("HostileQueueSelection");
  IL2CPP_STAGE(hooks, NavigationManager::Class::Method<void(POI*)>("OnPOIClick"),
               NavigationManager_OnPOIClick_HostileHook);
  IL2CPP_STAGE(hooks, ActionQueueManager::Class::Method<void(FleetPlayerData*)>("ClearQueue"),
               ActionQueueManager_ClearQueue_HostileHook);
  return hooks.Commit();
}
} // namespace

const Feature kHostileQueueSelection{"HostileQueueSelection", &Config::Patches::hostilequeueselectionhooks,
                                     InstallHostileQueueSelection, HostileQueueFrame, ResetHostileQueueSelection};
