#include "personal/quick_scan.h"
#include <stfc.sync.pb.h>
#include <cassert>
#include <iostream>
int main()
{
  using namespace Digit::PrimeServer::Models;
  PersonalStarbaseScan scan;
  scan.set_owner_user_id("player-z123"); scan.set_num_drydocks(4);
  scan.mutable_player_shield()->mutable_expirytime()->set_seconds(123456);
  const auto direct = ParsePersonalQuickScan(scan.SerializeAsString());
  assert(direct && direct->at("owner_id") == "player-z123" && direct->at("num_drydocks") == 4);
  assert(direct->at("shield_expiry_time") == 123456);
  PersonalStarbaseScanResponse wrapper;
  *wrapper.mutable_scan() = scan;
  const auto response = ParsePersonalQuickScan(wrapper.SerializeAsString());
  assert(response && response->at("parse_shape") == "response" && response->at("owner_id") == "player-z123");
  scan.set_owner_user_id("\xff\x81\x00", 3);
  assert(!ParsePersonalQuickScan(scan.SerializeAsString()));
  scan.set_owner_id("valid-owner");
  const auto alternate = ParsePersonalQuickScan(scan.SerializeAsString());
  assert(alternate && alternate->at("owner_id") == "valid-owner" && alternate->at("owner_user_id").is_null());
  assert(!ParsePersonalQuickScan("garbage"));
  assert(!ParsePersonalQuickScan(""));
  std::cout << "Personal quick scan direct/envelope, binary owner, shield and malformed tests passed\n";
}
