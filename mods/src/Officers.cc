#include "Officers.h"
#include "il2cpp_includes.h"
#include "il2cpp_resolver.h"

bool GetShipOfficers(Il2CppObject* shipObject, std::vector<OfficerInfo>& outOfficers)
{
  if (!shipObject)
    return false;

  // 1) Use the actual runtime class of this instance, not a hardcoded FindClass
  Il2CppClass* shipKlass = il2cpp_object_get_class(shipObject);
  if (!shipKlass)
    return false;

  FieldInfo* crewField = il2cpp_class_get_field_from_name(shipKlass, "Crew");
  if (!crewField)
    return false;

  Il2CppObject* crewObj = nullptr;
  il2cpp_field_get_value(shipObject, crewField, &crewObj);
  if (!crewObj)
    return false;

  Il2CppClass* crewKlass = il2cpp_object_get_class(crewObj);
  if (!crewKlass)
    return false;

  FieldInfo* officersField = il2cpp_class_get_field_from_name(crewKlass, "Officers");
  if (!officersField)
    return false;

  Il2CppObject* listObj = nullptr;
  il2cpp_field_get_value(crewObj, officersField, &listObj);
  if (!listObj)
    return false;

  Il2CppClass* listKlass = il2cpp_object_get_class(listObj);
  if (!listKlass)
    return false;

  FieldInfo* sizeField  = il2cpp_class_get_field_from_name(listKlass, "_size");
  FieldInfo* itemsField = il2cpp_class_get_field_from_name(listKlass, "_items");
  if (!sizeField || !itemsField)
    return false;

  int size = 0;
  il2cpp_field_get_value(listObj, sizeField, &size);

  Il2CppObject* itemsObj = nullptr;
  il2cpp_field_get_value(listObj, itemsField, &itemsObj);
  if (!itemsObj)
    return false;

  auto* itemsArray = reinterpret_cast<Il2CppArray*>(itemsObj);

  outOfficers.clear();
  outOfficers.reserve(size);

  // Safer: use the IL2CPP macros if you have them; otherwise, do pointer math carefully.
  // Assuming T = Il2CppObject* for List<OfficerWhatever>.
  Il2CppObject** data = reinterpret_cast<Il2CppObject**>(reinterpret_cast<char*>(itemsArray) + sizeof(Il2CppArray));

  for (int i = 0; i < size; ++i) {
    Il2CppObject* officerObj = data[i];
    if (!officerObj)
      continue;

    Il2CppClass* officerKlass = il2cpp_object_get_class(officerObj);
    if (!officerKlass)
      continue;

    FieldInfo* nameField  = il2cpp_class_get_field_from_name(officerKlass, "Name");
    FieldInfo* levelField = il2cpp_class_get_field_from_name(officerKlass, "Level");
    FieldInfo* tierField  = il2cpp_class_get_field_from_name(officerKlass, "Tier");

    if (!nameField || !levelField || !tierField)
      continue;

    OfficerInfo   info{};
    Il2CppString* nameStr = nullptr;
    int           level   = 0;
    int           tier    = 0;

    il2cpp_field_get_value(officerObj, nameField, &nameStr);
    il2cpp_field_get_value(officerObj, levelField, &level);
    il2cpp_field_get_value(officerObj, tierField, &tier);

    info.level = level;
    info.tier  = tier;

    // optional: convert nameStr if you actually want it
    // if (nameStr) info.name = IL2CPP::StringToUtf8(nameStr);

    outOfficers.push_back(std::move(info));
  }

  return true;
}
