#include "ShipStats.h"
#include "il2cpp_includes.h"
#include "il2cpp_resolver.h"

#include <iterator>

namespace {

FieldInfo* FindField(Il2CppClass* klass, const char* const* names, size_t count)
{
  if (!klass) {
    return nullptr;
  }

  for (size_t i = 0; i < count; ++i) {
    if (auto field = il2cpp_class_get_field_from_name(klass, names[i])) {
      return field;
    }
  }
  return nullptr;
}

bool ReadFloatField(Il2CppObject* obj, FieldInfo* field, float& value)
{
  if (!obj || !field) {
    return false;
  }

  il2cpp_field_get_value(obj, field, &value);
  return true;
}

bool ReadIntField(Il2CppObject* obj, FieldInfo* field, int& value)
{
  if (!obj || !field) {
    return false;
  }

  il2cpp_field_get_value(obj, field, &value);
  return true;
}

} // namespace

bool GetShipStats(void* shipObject, ShipStats& outStats)
{
  if (!shipObject)
    return false;

  Il2CppObject* obj = reinterpret_cast<Il2CppObject*>(shipObject);

  auto klass = obj->klass;
  if (!klass)
    return false;

  static const char* const hullNames[]   = {"Hull", "HullHealth", "HullHp", "CurrentHp", "currentHp", "Hp"};
  static const char* const shieldNames[] = {"Shield", "ShieldHealth", "ShieldHp", "CurrentShieldHp", "currentShieldHp"};
  static const char* const powerNames[]  = {"Power", "Strength", "power", "strength", "CombatPower"};
  static const char* const cargoNames[]  = {"Cargo", "CargoSpace", "cargoSpace", "CargoCapacity", "ResourceCargo"};
  static const char* const levelNames[]  = {"Level", "level"};

  auto hullField   = FindField(klass, hullNames, std::size(hullNames));
  auto shieldField = FindField(klass, shieldNames, std::size(shieldNames));
  auto powerField  = FindField(klass, powerNames, std::size(powerNames));
  auto cargoField  = FindField(klass, cargoNames, std::size(cargoNames));
  auto levelField  = FindField(klass, levelNames, std::size(levelNames));

  auto read_any = false;
  read_any |= ReadFloatField(obj, hullField, outStats.hull);
  read_any |= ReadFloatField(obj, shieldField, outStats.shield);
  read_any |= ReadFloatField(obj, powerField, outStats.power);
  read_any |= ReadFloatField(obj, cargoField, outStats.cargo);
  read_any |= ReadIntField(obj, levelField, outStats.level);

  return read_any;
}
