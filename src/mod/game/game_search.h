#pragma once

// Read-only search access to the galaxy and fleets already loaded by the client.
#include "fleet.h"
#include "navigation.h"

struct SearchGalaxy : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Models", "OptimisedGalaxy">;
  il2cpp::List<int64_t>* NodeIds()
  { return Get<"NodeIds", il2cpp::List<int64_t>*>(); }
  il2cpp::List<int32_t>* Levels()
  { return Get<"Levels", il2cpp::List<int32_t>*>(); }
  int64_t GalaxyId()
  { return Get<"GalaxyId", int64_t>(); }
};

struct SearchWorld : il2cpp::Object {
  using Class = GameWorldManager::Class;
  SearchGalaxy* ViewingGalaxy()
  { return Get<"ViewingGalaxy", SearchGalaxy*>(); }
};

struct SearchFleet : il2cpp::Object {
  using Class = FleetDeployedData::Class;
  UserProfile* User()
  { return Get<"User", UserProfile*>(); }
};
