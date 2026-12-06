#include "journal_decoder.h"
#include <Digit.PrimeServer.Models.pb.h>
#include <google/protobuf/util/time_util.h>
#include <limits>
#include <stdexcept>

namespace {
namespace model = Digit::PrimeServer::Models;
using json = nlohmann::json;

template<class Range> json Array(const Range& values)
{
  auto out = json::array();
  for (const auto& value : values) out.push_back(value);
  return out;
}
template<class Map> json Numbers(const Map& values)
{
  auto out = json::object();
  for (const auto& [key, value] : values) out[std::to_string(key)] = value;
  return out;
}
json Refs(const model::IdRefs& r)
{
  return {{"art_file_reference", r.artfilereference()}, {"loca_id", r.locaid()}, {"art_id", r.artid()}};
}
json Cargo(const model::JournalCargo& c) { return {{"resources", Numbers(c.resources())}}; }
json Fleet(const model::DeployedFleet& f, const model::JournalFleetData& side)
{
  json out = {{"uid", f.uid()}, {"fleet_id", f.fleetid()}, {"state", int(f.state())},
      {"type", int(f.fleettype())}, {"course_id", f.courseid()}, {"node_id", f.nodeid()},
      {"ship_ids", Array(f.shipids())}, {"hull_ids", Array(f.hullids())},
      {"attributes", Numbers(f.attributes())}, {"stats", Numbers(f.stats())},
      {"internal_stats", Numbers(f.internalstats())}, {"ship_levels", Numbers(f.shiplevels())},
      {"ship_tiers", Numbers(f.shiptiers())}, {"ship_level_percentages", Numbers(f.shiplevelpercentages())},
      {"ship_cosmetics", Numbers(f.shipcosmetics())}, {"status_effects", Numbers(f.statuseffects())},
      {"is_active", f.isactive()}, {"is_mining", f.ismining()}, {"is_destroyed", f.isdestroyed()},
      {"armada_attack_id", f.armadaattackid()}, {"multi_target_armada_id", f.multitargetarmadaid()},
      {"battle_opponent_fleet_id", f.battleopponentfleetid()}, {"battle_won", f.battlewon()},
      {"latest_course_vector_x", f.latestcoursevectorx()}, {"latest_course_vector_y", f.latestcoursevectory()},
      {"pursued_by_num", f.pursuedbynum()}, {"pursuit_target_id", f.pursuittargetid()},
      {"node_address", {{"galaxy", f.nodeaddress().galaxy()}, {"system", f.nodeaddress().system()},
          {"planet", f.nodeaddress().planet()}, {"instance", f.nodeaddress().instance()}}}};
  for (const char* name : {"ship_hps", "ship_shield_hps", "ship_dmg", "ship_shield_dmg", "ship_components",
                           "ship_stats", "ship_attributes"}) out[name] = json::object();
  for (const auto& [id, data] : f.shipstats()) out["ship_stats"][std::to_string(id)] = Numbers(data.shipattributes_());
  for (const auto& [id, data] : f.shipattributes()) out["ship_attributes"][std::to_string(id)] = Numbers(data.shipattributes_());
  for (const auto& [id, data] : f.deployedships()) out["ship_components"][std::to_string(id)] = Array(data.componentids());
  for (const auto& [id, data] : f.shipcomponents()) out["ship_components"][std::to_string(id)] = Array(data.componentids());
  for (const auto id : f.shipids()) {
    const auto key = std::to_string(id);
    for (int i = 0; i < side.shipids_size(); ++i) {
      if (side.shipids(i) != id) continue;
      if (i < side.maxshiphps_size()) out["ship_hps"][key] = side.maxshiphps(i);
      if (i < side.maxshipshps_size()) out["ship_shield_hps"][key] = side.maxshipshps(i);
      if (i < side.maxshiphps_size() && i < side.finalshiphps_size())
        out["ship_dmg"][key] = side.maxshiphps(i) - side.finalshiphps(i);
      if (i < side.maxshipshps_size() && i < side.finalshipshps_size())
        out["ship_shield_dmg"][key] = side.maxshipshps(i) - side.finalshipshps(i);
    }
  }
  out["active_buffs"] = json::array();
  for (const auto& b : f.activebuffs()) out["active_buffs"].push_back({{"buff_id", b.buffid()},
      {"activator_id", b.activatorid()}, {"ranks", Array(b.ranks())},
      {"activation_time", b.has_activationtime() ? json(google::protobuf::util::TimeUtil::ToString(b.activationtime())) : json(nullptr)},
      {"expiry_time", b.has_expirytime() ? json(google::protobuf::util::TimeUtil::ToString(b.expirytime())) : json(nullptr)}});
  out["last_update_time"] = f.has_lastupdatetime() ? json(google::protobuf::util::TimeUtil::ToString(f.lastupdatetime())) : json(nullptr);
  out["battle_start_time"] = f.has_battlestarttime() ? json(google::protobuf::util::TimeUtil::ToString(f.battlestarttime())) : json(nullptr);
  return out;
}
json Side(const model::JournalFleetData& f)
{
  json out = {{"battle_data_type", f.battledatatype()}, {"cargo_max", f.cargomax()},
      {"defense_rating", f.defenserating()}, {"health_rating", f.healthrating()},
      {"offense_rating", f.attackrating()}, {"officer_rating", f.officerrating()},
      {"num_drydocks", f.numdrydocks()}, {"ship_ids", Array(f.shipids())}, {"hull_ids", Array(f.hullids())},
      {"initial_ship_hps", Array(f.initialshiphps())}, {"final_ship_hps", Array(f.finalshiphps())},
      {"max_ship_hps", Array(f.maxshiphps())}, {"initial_ship_shps", Array(f.initialshipshps())},
      {"final_ship_shps", Array(f.finalshipshps())}, {"max_ship_shps", Array(f.maxshipshps())},
      {"initial_ship_levels", Array(f.initialshiplevels())}, {"final_ship_levels", Array(f.finalshiplevels())},
      {"initial_ship_level_percentages", Array(f.initialshiplevelpercentages())},
      {"final_ship_level_percentages", Array(f.finalshiplevelpercentages())},
      {"initial_cargo", Cargo(f.initialcargo())}, {"final_cargo", Cargo(f.finalcargo())},
      {"cargo_max_list", Array(f.cargomaxlist())}, {"armada_owner_id", f.armadaownerid()},
      {"ref_ids", f.has_refids() ? Refs(f.refids()) : json(nullptr)},
      {"deployed_fleets", json::object()}, {"fleets_officers", json::object()}, {"bridge_officers", json::array()}};
  for (const char* name : {"initial_cargo_list", "final_cargo_list"}) out[name] = json::array();
  for (const auto& c : f.initialcargolist()) out["initial_cargo_list"].push_back(Cargo(c));
  for (const auto& c : f.finalcargolist()) out["final_cargo_list"].push_back(Cargo(c));
  for (const auto& [id, fleet] : f.deployedfleets()) out["deployed_fleets"][std::to_string(id)] = Fleet(fleet, f);
  out["deployed_fleet"] = Fleet(f.deployedfleet(), f);
  for (const auto& entry : f.fleetsofficers()) {
    auto crew = json::array();
    if (entry.crewsize() > 0 && entry.crewsize() <= 100) crew = std::vector<json>(entry.crewsize(), nullptr);
    for (const auto& officer : entry.officers()) {
      const int slot = officer.slotindex();
      if (slot < 0 || slot >= 100) throw std::runtime_error("invalid journal officer slot");
      while (crew.size() <= static_cast<size_t>(slot)) crew.push_back(nullptr);
      crew[slot] = {{"id", officer.id()}, {"rank", officer.rank()}, {"level", officer.level()}};
    }
    out["fleets_officers"][std::to_string(entry.fleetid())] = std::move(crew);
  }
  return out;
}
json Journal(const model::JournalResponse& r)
{
  json out = {{"id", r.id()}, {"battle_duration", r.battleduration()}, {"battle_type", r.battletype()},
      {"initiator_wins", r.initiatorwins()}, {"initiator_fired_first", r.initiatorfiredfirst()},
      {"initiator_id", r.initiatorid()}, {"target_id", r.targetid()}, {"system_id", r.systemid()},
      {"coords", {{"x", r.coords().x()}, {"y", r.coords().y()}}},
      {"battle_time", r.has_battletime() ? json(google::protobuf::util::TimeUtil::ToString(r.battletime())) : json(nullptr)},
      {"resources_dropped", Numbers(r.resourcesdropped())}, {"resources_transferred", Numbers(r.resourcestransferred())},
      {"initiator_fleet_data", Side(r.initiatorfleetdata())}, {"target_fleet_data", Side(r.targetfleetdata())},
      {"battle_log", json::array()}};
  for (const auto& token : r.battlelog()) {
    auto value = json::parse(token, nullptr, false);
    out["battle_log"].push_back(value.is_number() ? std::move(value) : json(token));
  }
  const auto& c = r.battlecontextdata().contextdatamapping();
  out["battle_context_data"] = {{"context_data", {{"flags", c.flags()},
      {"multitarget_armada_information", {{"mta_id", c.multitargetarmadainformation().mtaid()},
          {"mta_size", c.multitargetarmadainformation().mtasize()}}},
      {"galactic_anomaly_data", {{"tournament_id", c.galacticanomalydata().tournamentid()},
          {"system_buffs", Numbers(c.galacticanomalydata().systembuffs())}}}}}};
  const auto& chest = r.chestdrop();
  out["chest_drop"] = {{"capacity", chest.capacity()}, {"current_count", chest.currentcount()},
      {"chests_gained", json::array()}, {"chests_discarded", json::array()},
      {"chest_id_refs", json::array()}, {"user_id_refs", Array(chest.useridrefs())}};
  auto item_json = [](const auto& item) { return json{{"type", int(item.type())}, {"count", item.count()},
      {"quantity", item.quantity()}}; };
  for (const auto& item : chest.chestsgained()) out["chest_drop"]["chests_gained"].push_back(item_json(item));
  for (const auto& item : chest.chestsdiscarded()) out["chest_drop"]["chests_discarded"].push_back(item_json(item));
  for (const auto& refs : chest.chestidrefs()) out["chest_drop"]["chest_id_refs"].push_back(Refs(refs));
  return {{"journal", std::move(out)}};
}
bool Matches(const json& value, uint64_t id)
{
  if (!value.is_object() || !value.contains("journal")) return false;
  const auto& journal = value.at("journal");
  if (!journal.is_object() || !journal.contains("id") || !journal.contains("battle_log")
      || !journal.at("battle_log").is_array()) return false;
  const auto& found = journal.at("id");
  return (found.is_number_unsigned() && found.get<uint64_t>() == id)
      || (found.is_number_integer() && found.get<int64_t>() > 0 && uint64_t(found.get<int64_t>()) == id)
      || (found.is_string() && found.get<std::string>() == std::to_string(id));
}
bool DecodeDirect(std::string_view bytes, uint64_t id, json& result)
{
  auto parsed = json::parse(bytes, nullptr, false);
  if (!parsed.is_discarded()) {
    if (!Matches(parsed, id)) return false;
    result = std::move(parsed);
    return true;
  }
  model::JournalResponse journal;
  if (!journal.ParseFromArray(bytes.data(), int(bytes.size())) || journal.id() <= 0
      || uint64_t(journal.id()) != id || !journal.has_initiatorfleetdata() || !journal.has_targetfleetdata()) return false;
  result = Journal(journal);
  return true;
}
}

nlohmann::json DecodeJournalResponse(std::string_view bytes, uint64_t expected_id)
{
  if (bytes.empty() || bytes.size() > 64 * 1024 * 1024 || expected_id == 0)
    throw std::runtime_error("empty/oversized journal response or invalid journal ID");
  json result;
  model::ServiceResponse envelope;
  if (envelope.ParseFromArray(bytes.data(), int(bytes.size()))) {
    if (envelope.has_error() && envelope.error().code() != 0)
      throw std::runtime_error("game returned a protobuf service error");
    for (const auto* groups : {&envelope.entitygroups(), &envelope.playerentitygroups()}) {
      for (const auto& group : *groups) {
        if ((int(group.type()) == 221 || int(group.type()) == 42) && DecodeDirect(group.group(), expected_id, result)) return result;
      }
    }
  }
  if (DecodeDirect(bytes, expected_id, result)) return result;
  throw std::runtime_error("unsupported or mismatched journal response; JSON/protobuf decoding failed");
}

nlohmann::json DecodeProfileResponse(std::string_view bytes, bool alliance)
{
  if (bytes.empty() || bytes.size() > 64 * 1024 * 1024) throw std::runtime_error("empty/oversized profile response");
  auto direct = json::parse(bytes, nullptr, false);
  if (direct.is_object()) return direct;
  auto convert = [alliance](std::string_view payload) -> json {
    auto out = json::object();
    if (alliance) {
      model::GetAllianceProfilesResponse response;
      if (!response.ParseFromArray(payload.data(), int(payload.size())) || response.allianceprofiles().empty()) return nullptr;
      for (const auto& profile : response.allianceprofiles()) {
        if (profile.id() > 0) out[std::to_string(profile.id())] = {{"id", profile.id()}, {"name", profile.name()}, {"tag", profile.tag()}};
      }
      return {{"alliances_info", std::move(out)}};
    }
    model::UserProfilesResponse response;
    if (!response.ParseFromArray(payload.data(), int(payload.size())) || response.userprofiles().empty()) return nullptr;
    for (const auto& profile : response.userprofiles()) {
      if (!profile.userid().empty()) out[profile.userid()] = {{"name", profile.name()}, {"alliance_id", profile.allianceid()}};
    }
    return {{"user_profiles", std::move(out)}};
  };
  model::ServiceResponse envelope;
  if (envelope.ParseFromArray(bytes.data(), int(bytes.size())) && (!envelope.has_error() || envelope.error().code() == 0)) {
    for (const auto* groups : {&envelope.entitygroups(), &envelope.playerentitygroups()}) {
      for (const auto& group : *groups) {
        // Only decode the requested entity type; arbitrary protobuf can parse successfully under the wrong schema.
        const bool matching = alliance ? group.type() == model::EntityGroup::TYPE_ALLIANCEPROFILES
                                       : group.type() == model::EntityGroup::TYPE_USERPROFILES;
        if (!matching) continue;
        auto decoded = convert(group.group());
        if (!decoded.is_null()) return decoded;
      }
    }
  }
  auto decoded = convert(bytes);
  if (!decoded.is_null()) return decoded;
  throw std::runtime_error("unsupported profile response");
}
