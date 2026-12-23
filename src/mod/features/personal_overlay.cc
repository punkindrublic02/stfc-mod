// Windows-only compatibility renderer. Native snapshots are collected on the normal game frame.
#include "features/features.h"
#if _WIN32
void          PersonalOverlayFrame();
const Feature kPersonalOverlay{"PersonalOverlay", &Config::Patches::overlayhooks, nullptr, PersonalOverlayFrame};
#endif
