#pragma once
#include "chat.h"
#include "fleet.h"
#include "server.h"
#include <il2cpp/enumerable.h>

struct PersonalMembers : il2cpp::Object {
  int32_t Count()
  { return Get<"Count", int32_t>(); }
  il2cpp::Enumerable* Keys()
  { return Get<"Keys", il2cpp::Enumerable*>(); }
};
struct PersonalAllianceProfile : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Models", "AllianceProfile">;
  int64_t Id()
  { return Get<"Id", int64_t>(); }
  PersonalMembers* Members()
  { return Get<"Members", PersonalMembers*>(); }
};
struct PersonalAllianceService : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Services", "AllianceServerService">;
  bool LocalProfile(PersonalAllianceProfile*& profile)
  { return Call<"TryGetLocalAllianceProfile", bool(PersonalAllianceProfile*&)>(profile); }
};
struct PersonalChatService : il2cpp::Object {
  using Class = ChatService::Class;
  UserProfile* LocalProfile()
  { return Call<"get__localUserProfileData", UserProfile*>(); }
  Il2CppString* LocalId()
  { return Call<"get__localUserId", Il2CppString*>(); }
  PersonalAllianceService* Alliances()
  { return Call<"get_AllianceServerService", PersonalAllianceService*>(); }
};
struct PersonalMessage : il2cpp::Object {
  using Class = ChatMessage::Class;
  il2cpp::CallResult<bool> Private()
  { return TryCall<"get_IsPrivate", bool()>(); }
  il2cpp::CallResult<bool> Admin()
  { return TryCall<"get_IsAdmin", bool()>(); }
  Il2CppString* Sender()
  { return Get<"SenderId", Il2CppString*>(); }
  Il2CppString* SenderName()
  { return Get<"SenderName", Il2CppString*>(); }
  Il2CppString* MessageId()
  { return Get<"MessageId", Il2CppString*>(); }
  Il2CppString* Text()
  { return Get<"RawText", Il2CppString*>(); }
};
struct PersonalProfile : il2cpp::Object {
  using Class = UserProfile::Class;
  int64_t AllianceId()
  { return Get<"AllianceId", int64_t>(); }
  Il2CppString* Name()
  { return Get<"Name", Il2CppString*>(); }
};
struct PersonalFleet : il2cpp::Object {
  using Class = FleetDeployedData::Class;
  Il2CppString* UserId()
  { return Get<"UserId", Il2CppString*>(); }
  PersonalProfile* User()
  { return Get<"User", PersonalProfile*>(); }
  il2cpp::List<il2cpp::Object*>* Buffs()
  { return Get<"ActiveBuffs", il2cpp::List<il2cpp::Object*>*>(); }
  int32_t Strength()
  { return Get<"Strength", int32_t>(); }
};
// Digit.Prime.Stats.StatType is a one-int value type, not an enum.
struct PersonalStatType {
  int32_t id;
};
struct PersonalPlayerFleet : il2cpp::Object {
  using Class = FleetPlayerData::Class;
  il2cpp::CallResult<IProgressData*> Stat(int32_t id)
  { return TryCall<"GetStat", IProgressData*(PersonalStatType)>(PersonalStatType{id}); }
};
struct PersonalStat : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.Prime.Stats", "IStatData">;
  int64_t Id()
  { return Get<"Id", int64_t>(); }
};
struct PersonalExpiry : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.Client.Core", "IExpires">;
  il2cpp::Nullable<unity::DateTime> ExpiresAt()
  { return Get<"ExpiresAt", il2cpp::Nullable<unity::DateTime>>(); }
};
struct PersonalBuff : il2cpp::Object {
  using Class = IBuffData::Class;
  int64_t Id()
  { return reinterpret_cast<PersonalStat*>(this)->Id(); }
  double Value()
  { return Get<"Value", double>(); }
  il2cpp::Nullable<unity::DateTime> ExpiresAt()
  { return reinterpret_cast<PersonalExpiry*>(this)->ExpiresAt(); }
};
