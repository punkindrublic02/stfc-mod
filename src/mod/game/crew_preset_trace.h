#pragma once

#include "server.h"
#include <il2cpp/enumerable.h>
#include <il2cpp/il2cpp.h>
#include <unordered_map>

namespace crew_trace_binding
{
struct Headers : il2cpp::Object {
  il2cpp::Enumerable* Keys()
  { return Get<"Keys", il2cpp::Enumerable*>(); }
  Il2CppString* Value(Il2CppString* key)
  {
    Il2CppString* value = nullptr;
    return Call<"TryGetValue", bool(Il2CppString*, Il2CppString*&)>(key, value) ? value : nullptr;
  }
};
struct Request : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Engine.HttpClient.Runtime", "Digit.Engine.HttpClient", "HttpRequest">;
  Il2CppString* Path()
  { return Get<"Path", Il2CppString*>(); }
  Il2CppString* RawPath()
  { return Get<"RawPath", Il2CppString*>(); }
  Il2CppString* Url()
  { return Get<"URL", Il2CppString*>(); }
  Il2CppString* RootUrl()
  { return Get<"ROOT_URL", Il2CppString*>(); }
  Headers* HeaderValues()
  { return Get<"Headers", Headers*>(); }
};
struct Post : Request {
  using Class = il2cpp::Class<"Digit.Engine.HttpClient.Runtime", "Digit.Engine.HttpClient", "CommonPostRequest">;
  Il2CppString* Body()
  { return Get<"Body", Il2CppString*>(); }
  il2cpp::Array<uint8_t>* RawBody()
  { return Get<"RawBody", il2cpp::Array<uint8_t>*>(); }
};
struct Stream : il2cpp::Object {
  // Only call on MemoryStream. ToArray copies without advancing Position or consuming the game's response.
  il2cpp::Array<uint8_t>* CopyBytes()
  { return Call<"ToArray", il2cpp::Array<uint8_t>*>(); }
};
struct MemoryStream : Stream {
  using Class = il2cpp::Class<"mscorlib", "System.IO", "MemoryStream">;
};
struct Response : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Engine.HttpClient.Runtime", "Digit.Engine.HttpClient", "HttpResponse">;
  Request* OriginalRequest()
  { return Get<"Request", Request*>(); }
  auto Status()
  { return TryCall<"get_ResponseCode", int32_t>(); }
  Headers* HeaderValues()
  { return Get<"Headers", Headers*>(); }
  Il2CppString* CachedBody()
  { return Field<"_body", Il2CppString*>(); }
  Stream* BodyStream()
  { return Get<"ResponseStream", Stream*>(); }
};
struct DownloadHandler : il2cpp::Object {
  using Class = il2cpp::Class<"UnityEngine.UnityWebRequestModule", "UnityEngine.Networking", "DownloadHandler">;
  il2cpp::Array<uint8_t>* Data()
  { return Get<"data", il2cpp::Array<uint8_t>*>(); }
};
struct UnityRequest : il2cpp::Object {
  using Class = il2cpp::Class<"UnityEngine.UnityWebRequestModule", "UnityEngine.Networking", "UnityWebRequest">;
  DownloadHandler* Handler()
  { return Get<"downloadHandler", DownloadHandler*>(); }
};
struct Job : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Engine.HttpClient.Runtime", "Digit.Engine.HttpClient", "HttpJob">;
  Response* Reply()
  { return Field<"Response", Response*>(); }
  il2cpp::Array<uint8_t>* DownloadedBytes()
  {
    auto* request = Field<"UnityRequest", UnityRequest*>();
    auto* handler = request ? request->Handler() : nullptr;
    return handler ? handler->Data() : nullptr;
  }
};
struct Client : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Engine.HttpClient.Runtime", "Digit.Engine.HttpClient", "DigitHttpClient">;
};

inline bool RegistryHasReferenceContext()
{
  const auto method = GameServerModelRegistry::Method("ProcessResultInternal");
  if (!method || !method.Info()->parameters_count)
    return false;
  const auto* type = method.Info()->parameters[0];
  if (type->byref
      || (type->type != IL2CPP_TYPE_CLASS && type->type != IL2CPP_TYPE_OBJECT && type->type != IL2CPP_TYPE_GENERICINST))
    return false;
  auto* parameter = il2cpp_class_from_type(type);
  return !type->byref && parameter && !il2cpp_class_is_valuetype(parameter);
}
inline Response* RegistryResponse(void* context)
{
  if (!context)
    return nullptr;
  auto* object         = static_cast<Il2CppObject*>(context);
  auto* response_class = Response::Class::Raw();
  if (!response_class)
    return nullptr;
  if (il2cpp_class_is_assignable_from(response_class, object->klass))
    return reinterpret_cast<Response*>(object);
  // Metadata is stable; do not rescan every response's context while tracing is enabled.
  static thread_local std::unordered_map<Il2CppClass*, FieldInfo*> fields;
  auto [found, inserted] = fields.try_emplace(object->klass, nullptr);
  for (auto* klass = inserted ? object->klass : nullptr; klass && !found->second;
       klass       = il2cpp_class_get_parent(klass)) {
    void* iterator = nullptr;
    while (auto* field = il2cpp_class_get_fields(klass, &iterator)) {
      if (il2cpp_field_get_flags(field) & FIELD_ATTRIBUTE_STATIC)
        continue;
      auto* field_class = il2cpp_class_from_type(il2cpp_field_get_type(field));
      if (!field_class || !il2cpp_class_is_assignable_from(response_class, field_class))
        continue;
      found->second = field;
      break;
    }
  }
  Response* response = nullptr;
  if (found->second)
    il2cpp_field_get_value(object, found->second, &response);
  return response;
}
} // namespace crew_trace_binding
