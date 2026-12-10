#pragma once

#include "il2cpp.h"

namespace il2cpp
{
// Bind the non-generic interfaces so explicit implementations dispatch through their interface slots.
struct Enumerator : Object {
  using Class = il2cpp::Class<"mscorlib", "System.Collections", "IEnumerator">;

  bool MoveNext()
  { return Call<"MoveNext", bool>(); }
  Object* Current()
  { return Get<"Current", Object*>(); }
};

struct Enumerable : Object {
  using Class = il2cpp::Class<"mscorlib", "System.Collections", "IEnumerable">;

  Enumerator* GetEnumerator()
  { return Call<"GetEnumerator", Enumerator*>(); }
};

struct Disposable : Object {
  using Class = il2cpp::Class<"mscorlib", "System", "IDisposable">;

  void Dispose()
  { Call<"Dispose">(); }
};
} // namespace il2cpp
