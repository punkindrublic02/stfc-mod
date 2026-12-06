#include <il2cpp/il2cpp_helper.h>

#include "stability_metrics.h"

#include "prime/AllianceStarbaseObjectViewerWidget.h"
#include "prime/AnimatedRewardsScreenViewController.h"
#include "prime/ArmadaObjectViewerWidget.h"
#include "prime/CelestialObjectViewerWidget.h"
#include "prime/EmbassyObjectViewer.h"
#include "prime/FleetBarViewController.h"
#include "prime/FullScreenChatViewController.h"
#include "prime/HousingObjectViewerWidget.h"
#include "prime/MiningObjectViewerWidget.h"
#include "prime/MissionsObjectViewerWidget.h"
#include "prime/NavigationInteractionUIViewController.h"
#include "prime/PreScanTargetWidget.h"
#include "prime/StarNodeObjectViewerWidget.h"

#include <EASTL/unordered_map.h>
#include <EASTL/unordered_set.h>
#include <EASTL/vector.h>
#include <spdlog/spdlog.h>
#include <spud/detour.h>
#include <spud/signature.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

std::mutex                                                   tracked_objects_mutex;
eastl::unordered_map<Il2CppClass*, eastl::vector<uintptr_t>> tracked_objects;

void add_to_tracking_recursive(Il2CppClass* klass, void* _this)
{
  if (!klass) {
    return;
  }

  auto& tracked_object_vector = tracked_objects[klass];
  if (std::find(tracked_object_vector.begin(), tracked_object_vector.end(), uintptr_t(_this))
      != tracked_object_vector.end()) {
    StabilityMetrics::RecordTrackerDuplicate();
    return add_to_tracking_recursive(klass->parent, _this);
  }

  tracked_object_vector.emplace_back(uintptr_t(_this));
  StabilityMetrics::RecordTrackedAdd();

  return add_to_tracking_recursive(klass->parent, _this);
}

void remove_from_tracking_all(void* _this)
{
#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  for (auto& [klass, tracked_object_vector] : tracked_objects) {
    tracked_object_vector.erase_first(uintptr_t(_this));
  }
  StabilityMetrics::RecordTrackedRemove();
#undef GET_CLASS
}

void remove_from_tracking_recursive(Il2CppClass* klass, void* _this)
{
#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  if (!GET_CLASS(klass)) {
    return;
  }

  if (tracked_objects.find(klass) == tracked_objects.end()) {
    return;
  }

  auto& tracked_object_vector = tracked_objects[GET_CLASS(klass->parent)];
  tracked_object_vector.erase_first(uintptr_t(_this));
  return remove_from_tracking_recursive(GET_CLASS(klass->parent), _this);
#undef GET_CLASS
}

void (*GC_register_finalizer_inner)(unsigned __int64 obj, void (*fn)(void*, void*), void* cd,
                                    void (**ofn)(void*, void*), void** ocd) = nullptr;

void track_finalizer(void* _this, void*)
{
#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  spdlog::trace("Clearing {}({})", (void*)_this, GET_CLASS(((Il2CppObject*)_this)->klass)->name);
  remove_from_tracking_all(_this);
#undef GET_CLASS
}

void* track_ctor(auto original, void* _this)
{
  auto obj = original(_this);
  if (_this == nullptr || GC_register_finalizer_inner == nullptr) {
    return _this;
  }

  std::scoped_lock lk{tracked_objects_mutex};
  auto             cls = (Il2CppObject*)_this;
  spdlog::trace("Tracking {}({})", _this, cls->klass->name);
  typedef void      (*FinalizerCallback)(void* object, void* client_data);
  FinalizerCallback oldCallback = nullptr;
  void*             oldData     = nullptr;
  GC_register_finalizer_inner((intptr_t)_this, track_finalizer, nullptr, &oldCallback, &oldData);
  assert(!oldCallback);
  add_to_tracking_recursive(cls->klass, _this);
  return obj;
}

void track_destroy(auto original, Il2CppObject* _this, uint64_t a2, uint64_t a3)
{
#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  if (_this != nullptr) {
    std::scoped_lock lk{tracked_objects_mutex};
    spdlog::trace("Clearing {}({})", (void*)_this, GET_CLASS(_this->klass)->name);
    remove_from_tracking_all(_this);
  }
  return original(_this, a2, a3);
#undef GET_CLASS
}

void track_free(auto original, void* _this)
{
#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  if (_this != nullptr) {
    std::scoped_lock lk{tracked_objects_mutex};
    auto             cls = (Il2CppObject*)_this;
    remove_from_tracking_all(_this);
    return original(_this);
  }
#undef GET_CLASS
}

void calc_liveness_hook(auto original, void* state)
{
  const auto started_at = std::chrono::steady_clock::now();

  original(state);

  std::scoped_lock                                    lk{tracked_objects_mutex};
  eastl::vector<eastl::pair<Il2CppClass*, uintptr_t>> objects_to_free;
  eastl::unordered_set<uintptr_t>                     objects_seen;
#define IS_MARKED(obj) (((size_t)(obj)->klass) & (size_t)1)
  for (auto& [klass, objects] : tracked_objects) {
    for (auto object : objects) {
      if (IS_MARKED((Il2CppObject*)object) && objects_seen.find(object) == objects_seen.end()) {
        objects_to_free.emplace_back(klass, object);
        objects_seen.emplace(object);
      }
    }
  }

#undef IS_MARKED

#define GET_CLASS(obj) ((Il2CppClass*)(((size_t)obj) & ~(size_t)1))
  for (auto& [klass, object] : objects_to_free) {
    spdlog::trace("Clearing {}({})", (void*)object, GET_CLASS(klass)->name);
    remove_from_tracking_all((void*)object);
  }
#undef GET_CLASS

  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - started_at)
                              .count();
  StabilityMetrics::RecordLivenessPass(static_cast<uint64_t>(elapsed_ms), objects_to_free.size());
}

static eastl::unordered_set<void*> seen_ctor;
static eastl::unordered_set<void*> seen_destroy;

template <typename T> void TrackObject()
{
  auto& object_class = T::get_class_helper();
  auto  ctor         = object_class.GetMethod(".ctor");
  auto  on_destroy   = object_class.GetMethod("OnDestroy");
  if (ctor == nullptr) {
    spdlog::debug("Object tracker: missing ctor for {}", object_class.get_cls() ? object_class.get_cls()->name : "?");
  } else
  if (seen_ctor.find(ctor) == seen_ctor.end()) {
    SPUD_STATIC_DETOUR(ctor, track_ctor);
    seen_ctor.emplace(ctor);
  }

  if (on_destroy == nullptr) {
    spdlog::debug("Object tracker: missing OnDestroy for {}",
                  object_class.get_cls() ? object_class.get_cls()->name : "?");
  } else
  if (seen_destroy.find(on_destroy) == seen_destroy.end()) {
    SPUD_STATIC_DETOUR(on_destroy, track_destroy);
    seen_destroy.emplace(on_destroy);
  }
}

static eastl::pair<size_t, size_t> object_tracker_counts()
{
  std::scoped_lock lk{tracked_objects_mutex};

  size_t class_count  = tracked_objects.size();
  size_t object_count = 0;
  for (const auto& [klass, objects] : tracked_objects) {
    object_count += objects.size();
  }
  return {class_count, object_count};
}

static void start_stability_monitor()
{
  static std::atomic_bool started{false};
  if (started.exchange(true)) {
    return;
  }

  std::thread([]() {
    while (true) {
      std::this_thread::sleep_for(std::chrono::seconds(30));
      const auto [class_count, object_count] = object_tracker_counts();
      spdlog::info(
          "[Stability] tracked_classes={} tracked_refs={} target_reads={} target_valid={} target_lost={} "
          "target_no_widget={} target_no_battle={} target_no_deployed={} target_no_fleet_id={} "
          "target_pending_fleet_id={} last_target={} tracker_adds={} tracker_removes={} duplicate_refs={} "
          "liveness_passes={} liveness_removed={} max_liveness_ms={}",
          class_count, object_count, StabilityMetrics::TargetReads(), StabilityMetrics::TargetValidReads(),
          StabilityMetrics::TargetLostTransitions(), StabilityMetrics::TargetMissingWidget(),
          StabilityMetrics::TargetMissingBattleTarget(), StabilityMetrics::TargetMissingDeployed(),
          StabilityMetrics::TargetMissingFleetId(), StabilityMetrics::TargetPendingFleetId(),
          StabilityMetrics::LastTargetFleetId(),
          StabilityMetrics::TrackedAdds(), StabilityMetrics::TrackedRemoves(), StabilityMetrics::TrackerDuplicates(),
          StabilityMetrics::LivenessPasses(), StabilityMetrics::LivenessRemoved(), StabilityMetrics::MaxLivenessMs());
    }
  }).detach();
}

void InstallObjectTrackers()
{
  start_stability_monitor();

#if _WIN32
  auto GC_register_finalizer_inner_matches =
      spud::find_in_module("40 56 57 41 57 48 83 EC ? 83 3D", "GameAssembly.dll");
#else
#if SPUD_ARCH_ARM64
  auto GC_register_finalizer_inner_matches = spud::find_in_module(
    "FF 83 02 D1 FC 6F 04 A9 FA 67 05 A9 F8 5F 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 7B 09 A9 FD 43 02 91 E4 0F 03 A9", "GameAssembly.dylib");
#else
  auto GC_register_finalizer_inner_matches = spud::find_in_module(
      "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 83 EC ? 4C 89 45 ? 48 89 4D ? 83 3D", "GameAssembly.dylib");
#endif
#endif

  if (GC_register_finalizer_inner_matches.size() == 0) {
    spdlog::warn("Object tracker: GC_register_finalizer_inner signature not found; constructor tracking disabled");
    return;
  }
  const auto GC_register_finalizer_inner_match = GC_register_finalizer_inner_matches.get(0);
  GC_register_finalizer_inner = (decltype(GC_register_finalizer_inner))GC_register_finalizer_inner_match.address();

  TrackObject<PreScanTargetWidget>();
  TrackObject<FleetBarViewController>();
  TrackObject<AllianceStarbaseObjectViewerWidget>();
  TrackObject<AnimatedRewardsScreenViewController>();
  TrackObject<ArmadaObjectViewerWidget>();
  TrackObject<CelestialObjectViewerWidget>();
  TrackObject<EmbassyObjectViewer>();
  TrackObject<FullScreenChatViewController>();
  TrackObject<HousingObjectViewerWidget>();
  TrackObject<MiningObjectViewerWidget>();
  TrackObject<MissionsObjectViewerWidget>();
  TrackObject<NavigationInteractionUIViewController>();
  TrackObject<StarNodeObjectViewerWidget>();

  SPUD_STATIC_DETOUR(il2cpp_unity_liveness_finalize, calc_liveness_hook);
}

bool InstallSystemScanHooks()
{
  return false;
}
