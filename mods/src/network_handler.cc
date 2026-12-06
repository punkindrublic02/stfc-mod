// Example: in some network_handler.cc where you parse fleet cargo messages
#include "fleet_state.h"
#include <string>

// Pseudo-code: parse a message that contains fleetId, current, max
void OnCargoMessageReceived(int fleetId, int current, int max)
{
  UpdateFleetCargo(fleetId, current, max);
}
