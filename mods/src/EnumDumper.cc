#include "EnumDumper.h"

#include <filesystem>
#include <fstream>

#include <spdlog/spdlog.h>

#include "il2cpp_includes.h"
#include "il2cpp_resolver.h"
#include <il2cpp/il2cpp-functions.h>

// Simple helper to convert Il2CppString* -> std::string
static std::string Il2CppStringToUtf8(Il2CppString* str)
{
  if (!str)
    return {};

  // il2cpp_string_chars returns UTF-16
  const Il2CppChar* chars = il2cpp_string_chars(str);
  int               len   = il2cpp_string_length(str);

  std::u16string u16(chars, chars + len);
  std::string    out;
  out.reserve(len);

  // naive UTF-16 -> UTF-8 (good enough for EN strings; replace with your own if you already have one)
  for (char16_t c : u16) {
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
    } else {
      // fallback: replace non-ASCII with '?'
      out.push_back('?');
    }
  }
  return out;
}

static bool g_dumped = false;

static void DumpSpec(const char* assembly, const char* ns, const char* klass, const char* listField,
                     const char* outputName)
{
  Il2CppClass* specClass = IL2CPP::FindClass(assembly, ns, klass);
  if (!specClass) {
    spdlog::error("[EnumDump] Class not found: {}.{}", ns, klass);
    return;
  }

  FieldInfo* allField = il2cpp_class_get_field_from_name(specClass, listField);
  if (!allField) {
    spdlog::error("[EnumDump] Field '{}' not found in {}.{}", listField, ns, klass);
    return;
  }

  Il2CppObject* listObj = nullptr;
  il2cpp_field_static_get_value(allField, &listObj);
  if (!listObj) {
    spdlog::warn("[EnumDump] List '{}' is null for {}.{}", listField, ns, klass);
    return;
  }

  Il2CppClass* listClass = il2cpp_object_get_class(listObj);

  FieldInfo* sizeField  = il2cpp_class_get_field_from_name(listClass, "_size");
  FieldInfo* itemsField = il2cpp_class_get_field_from_name(listClass, "_items");

  if (!sizeField || !itemsField) {
    spdlog::error("[EnumDump] List<T> fields missing for {}.{}", ns, klass);
    return;
  }

  int size = 0;
  il2cpp_field_get_value(listObj, sizeField, &size);

  Il2CppObject* itemsObj = nullptr;
  il2cpp_field_get_value(listObj, itemsField, &itemsObj);
  if (!itemsObj) {
    spdlog::warn("[EnumDump] _items is null for {}.{}", ns, klass);
    return;
  }

  auto*  arr  = reinterpret_cast<Il2CppArray*>(itemsObj);
  auto** data = reinterpret_cast<Il2CppObject**>(reinterpret_cast<char*>(arr) + sizeof(Il2CppArray));

  std::filesystem::create_directories("mods/db/enums");

  std::ofstream out(std::string("mods/db/enums/") + outputName + ".json");
  out << "{\n";

  for (int i = 0; i < size; i++) {
    Il2CppObject* entry = data[i];
    if (!entry)
      continue;

    Il2CppClass* entryClass = il2cpp_object_get_class(entry);
    if (!entryClass)
      continue;

    FieldInfo* idField   = il2cpp_class_get_field_from_name(entryClass, "Id");
    FieldInfo* nameField = il2cpp_class_get_field_from_name(entryClass, "Name");
    if (!idField || !nameField)
      continue;

    int id = 0;
    il2cpp_field_get_value(entry, idField, &id);

    Il2CppString* nameStr = nullptr;
    il2cpp_field_get_value(entry, nameField, &nameStr);

    std::string name = Il2CppStringToUtf8(nameStr);

    out << "  \"" << id << "\": \"" << name << "\"";
    if (i < size - 1)
      out << ",";
    out << "\n";
  }

  out << "}\n";
  out.close();

  spdlog::info("[EnumDump] Dumped {} entries for {}", size, outputName);
}

void DumpAllEnums()
{
  if (g_dumped)
    return;

  g_dumped = true;

  spdlog::info("[EnumDump] Starting enum dump...");

  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "ShipSpec", "All", "ships");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "OfficerSpec", "All", "officers");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "ResearchSpec", "All", "research");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "ResourceSpec", "All", "resources");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "BuffSpec", "All", "buffs");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "TraitSpec", "All", "traits");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "TechSpec", "All", "tech");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "BuildingSpec", "All", "buildings");
  DumpSpec("Assembly-CSharp", "Digit.PrimeServer.Models", "SystemSpec", "All", "systems");

  spdlog::info("[EnumDump] Enum dump complete.");
}
