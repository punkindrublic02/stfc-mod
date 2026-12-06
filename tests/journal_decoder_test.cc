#include "journal_decoder.h"
#include <Digit.PrimeServer.Models.pb.h>
#include <iostream>
#include <stdexcept>

namespace model = Digit::PrimeServer::Models;
static void Check(bool condition, const char* message)
{
  if (!condition) throw std::runtime_error(message);
}
template<class Function> static void Rejects(Function fn, const char* message)
{
  bool rejected = false;
  try { fn(); } catch (const std::exception&) { rejected = true; }
  Check(rejected, message);
}
int main()
{
  try {
    constexpr int64_t id = 9007199254740993LL;
    model::JournalResponse journal;
    journal.set_id(id);
    journal.set_battleduration(30);
    journal.set_initiatorid("player-a");
    journal.set_targetid("mar_61");
    journal.mutable_battletime()->set_seconds(1700000000);
    journal.add_battlelog("1");
    journal.add_battlelog("-1");
    journal.add_battlelog("1.25");
    journal.add_battlelog("9007199254740993");
    auto side = journal.mutable_initiatorfleetdata();
    side->add_shipids(123);
    side->add_hullids(456);
    side->add_maxshiphps(1000);
    side->add_finalshiphps(800);
    side->add_maxshipshps(2000);
    side->add_finalshipshps(1500);
    (*side->mutable_initialcargo()->mutable_resources())[11] = 250;
    auto fleet = &(*side->mutable_deployedfleets())[789];
    fleet->set_uid("player-a");
    fleet->set_fleetid(789);
    fleet->add_shipids(123);
    fleet->add_hullids(456);
    (*fleet->mutable_shipcomponents())[123].add_componentids(12);
    (*fleet->mutable_shipstats())[123].mutable_shipattributes_()->insert({2, 1.5f});
    auto crew = side->add_fleetsofficers();
    crew->set_fleetid(789);
    crew->set_crewsize(3);
    auto officer = crew->add_officers();
    officer->set_id(99);
    officer->set_slotindex(2);
    officer->set_level(10);
    journal.mutable_targetfleetdata()->mutable_deployedfleet()->set_uid("mar_61");
    journal.mutable_battlecontextdata()->mutable_contextdatamapping()->set_flags(8);

    const auto decoded = DecodeJournalResponse(journal.SerializeAsString(), id);
    const auto& out = decoded.at("journal");
    Check(out.at("id").get<int64_t>() == id, "64-bit journal ID must remain exact");
    Check(out.at("battle_log").at(3).get<int64_t>() == id, "numeric tokens must not round through double");
    Check(out.at("battle_log").at(1) == -1 && out.at("battle_log").at(2) == 1.25, "signed/float tokens must remain numeric");
    const auto& f = out.at("initiator_fleet_data");
    Check(f.at("deployed_fleets").at("789").at("ship_hps").at("123") == 1000, "legacy ship HP mapping");
    Check(f.at("deployed_fleets").at("789").at("ship_dmg").at("123") == 200, "legacy hull damage mapping");
    Check(f.at("deployed_fleets").at("789").at("ship_components").at("123").at(0) == 12, "components must survive conversion");
    Check(f.at("fleets_officers").at("789").at(0).is_null(), "empty officer slots must remain empty");
    Check(f.at("fleets_officers").at("789").at(2).at("id") == 99, "officers must retain slot index");
    Check(f.at("initial_cargo").at("resources").at("11") == 250, "cargo resources must survive conversion");
    Check(out.at("battle_time") == "2023-11-14T22:13:20Z", "timestamps must retain UTC");

    model::ServiceResponse envelope;
    auto group = envelope.add_entitygroups();
    group->set_type(static_cast<model::EntityGroup::Type>(221));
    group->set_group(journal.SerializeAsString());
    Check(DecodeJournalResponse(envelope.SerializeAsString(), id) == decoded, "service envelope must unwrap battle report");
    envelope.clear_entitygroups();
    group = envelope.add_playerentitygroups();
    group->set_type(model::EntityGroup::TYPE_JSON);
    group->set_group(decoded.dump());
    Check(DecodeJournalResponse(envelope.SerializeAsString(), id) == decoded, "player JSON envelope must remain supported");
    Check(DecodeJournalResponse(decoded.dump(), id) == decoded, "legacy JSON must remain unchanged");
    Rejects([&] { DecodeJournalResponse(journal.SerializeAsString(), id + 1); }, "mismatched IDs must be rejected");
    Rejects([&] { DecodeJournalResponse("\x0a\xff", id); }, "truncated protobuf must be rejected");
    Rejects([&] { DecodeJournalResponse("{}", id); }, "empty JSON must not become a fake battle");
    model::UserProfilesResponse profiles;
    auto profile = profiles.add_userprofiles();
    profile->set_userid("player-a"); profile->set_name("Player A"); profile->set_allianceid(17);
    Check(DecodeProfileResponse(profiles.SerializeAsString(), false).at("user_profiles").at("player-a").at("name") == "Player A", "protobuf name enrichment");
    std::cout << "Journal JSON/protobuf, envelope, numeric precision, legacy fleet mapping and profile tests passed\n";
    return 0;
  } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
