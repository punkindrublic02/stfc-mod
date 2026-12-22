#include "personal/stronghold_readiness.h"
#include <iostream>
#include <stdexcept>

static void Check(bool ok, const char* message)
{
  if (!ok) throw std::runtime_error(message);
}

int main()
{
  try {
    Check(IsStrongholdAmplifier(51364806) && IsStrongholdAmplifier(4255576675), "catalog bounds");
    Check(!IsStrongholdAmplifier(3911748181), "artifact is not an amplifier");
    ObserveLocalStrongholdBuffs({{51364806, 1500}}, 900);
    ObserveLocalStrongholdArtifact(6, 900);
    SetStrongholdIdentity("self", 7);
    Check(GetStrongholdPlayers()[0].buffs.size() == 1 && GetStrongholdPlayers()[0].artifact_level == 6,
          "startup data must survive late chat identity");
    SetStrongholdRoster(7, {"self", "ally", "unknown"});
    SetStrongholdProfile("ally", "Ally", 7);
    SetStrongholdProfile("enemy", "Enemy", 9);
    ObserveLocalStrongholdArtifact(12, 1000);
    ObserveLocalStrongholdBuffs({{51364806, 1600}, {51364806, 1600}, {77387058, 1030},
        {199475811, 0}, {999, 1600}}, 1000);
    auto rows = GetStrongholdPlayers();
    Check(rows.size() == 3, "roster only, no enemy rows");
    for (const auto& row : rows) {
      if (!row.self) continue;
      auto estimate = EstimateStronghold(row, 1010, 60, 600);
      Check(estimate.stacks == 1 && estimate.percent == 16, "dedup and expire before launch");
      Check(estimate.unknown_expiries == 1, "missing expiry must remain unknown");
      Check(estimate.next_expiry == 1030, "next expiry includes stacks lost before launch");
      Check(EstimateStronghold(row, 1700, 0, 600).percent == 12, "expired buffs excluded");
      Check(EstimateStronghold(row, 1100, 0, 30).percent == 12, "stale buffs excluded");
    }
    ObserveStrongholdBuffs("ally", {{51364806, 2000}}, 1200, "Ship 123");
    ObserveStrongholdBuffs("ally", {}, 900, "Battle snapshot");
    rows = GetStrongholdPlayers();
    for (const auto& row : rows) if (row.id == "ally") {
      Check(row.observed_at == 1200 && row.buffs.size() == 1, "backlog must not overwrite current scan");
      Check(!EstimateStronghold(row, 1200, 0, 600).artifact_known, "artifact not inferred from absence");
    }
    ObserveStrongholdBuffs("ally", {}, 1300, "Ship 123");
    for (const auto& row : GetStrongholdPlayers()) if (row.id == "ally")
      Check(row.buffs.empty() && row.buffs_known, "new empty snapshot removes buffs");
    ObserveLocalStrongholdArtifact(99, 2000);
    ObserveStrongholdBuffs("ally", {{51364806, 1500}, {51364806, 1400}}, 1350, "Ship 123");
    for (const auto& row : GetStrongholdPlayers()) if (row.id == "ally")
      Check(row.buffs.size() == 1 && row.buffs[0].expiry == 1400, "duplicate fleet expiry is conservative");
    ObserveStrongholdBuffs("ally", {{51364806, 2000, 0, 0}, {3911748181, 0, 8, 0}}, 1400, "Ship 456");
    for (const auto& row : GetStrongholdPlayers()) if (row.id == "ally") {
      const auto value = EstimateStronghold(row, 1400, 0, 600);
      Check(value.stacks == 0 && value.percent == 8 && value.artifact_known,
            "ship artifact uses observed value; zero amplifier must not become 4 percent");
      Check(row.source == "Ship 456", "ship identity is visible");
    }
    SetStrongholdIdentity("another", 8);
    Check(GetStrongholdPlayers().size() == 1 && GetStrongholdPlayers()[0].artifact_level == -1,
          "account switch clears state");
    std::cout << "Stronghold readiness tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
