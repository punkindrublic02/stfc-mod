#pragma once

#include <cstdint>

namespace galaxy_navigation
{
// Only the authenticated home or regional destination may be used by the two galaxy buttons.
inline bool ValidDestination(int32_t instance, int64_t galaxy, int32_t type, bool veil)
{ return instance >= 0 && galaxy >= 0 && type == (veil ? 2 : 0) && (veil ? galaxy != 0 : galaxy == 0); }

inline bool IsDestination(bool galaxy_screen, int32_t viewed_instance, int64_t viewed_galaxy,
                          int32_t destination_instance, int64_t destination_galaxy)
{ return galaxy_screen && viewed_instance == destination_instance && viewed_galaxy == destination_galaxy; }
} // namespace galaxy_navigation
