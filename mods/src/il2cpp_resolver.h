#pragma once
#include "il2cpp_includes.h"
#include <cstring>

namespace IL2CPP
{

inline Il2CppClass* FindClass(const char* imageName, const char* namesp, const char* name)
{
  Il2CppDomain* domain = il2cpp_domain_get();
  if (!domain)
    return nullptr;

  size_t                 count      = 0;
  const Il2CppAssembly** assemblies = il2cpp_domain_get_assemblies(domain, &count);
  if (!assemblies)
    return nullptr;

  for (size_t i = 0; i < count; ++i) {
    const Il2CppAssembly* asmDef = assemblies[i];
    if (!asmDef || !asmDef->image)
      continue;

    const char* thisImageName = il2cpp_image_get_name(asmDef->image);
    if (thisImageName && std::strcmp(thisImageName, imageName) == 0) {
      return il2cpp_class_from_name(asmDef->image, namesp, name);
    }
  }

  return nullptr;
}

// NOTE: const MethodInfo* to match il2cpp_class_get_methods
inline const MethodInfo* FindMethod(Il2CppClass* klass, const char* name, int paramCount)
{
  if (!klass)
    return nullptr;

  void* iter = nullptr;
  while (const MethodInfo* method = il2cpp_class_get_methods(klass, &iter)) {
    if (method->name && std::strcmp(method->name, name) == 0) {
      if (method->parameters_count == paramCount)
        return method;
    }
  }

  return nullptr;
}

// No il2cpp_method_get_pointer in your headers → use methodPointer
inline void* GetMethodPointer(const MethodInfo* method)
{
  if (!method)
    return nullptr;
  return const_cast<void*>(reinterpret_cast<const void*>(method->methodPointer));
}

} // namespace IL2CPP
