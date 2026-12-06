#pragma once

#include "ShipStats.h"
#include <stdint.h>


// Main API used by overlay.cc (and anywhere else)
bool GetCurrentTargetShipStats(ShipStats& outStats);
