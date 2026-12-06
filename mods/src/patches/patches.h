#pragma once
void InstallUiScaleHooks();
void InstallZoomHooks();
void InstallBuffFixHooks();

void InstallFreeResizeHooks();

void InstallToastBannerHooks();
void InstallPanHooks();
void InstallImproveResponsivenessHooks();
void InstallHotkeyHooks();
void InstallTestPatches();
void InstallMiscPatches();
void InstallChatPatches();
void InstallResolutionListFix();
void InstallTempCrashFixes();
void InstallSyncPatches();
void InstallObjectTrackers();
void PythonSenderThread(SOCKET sock);
bool InstallOverlayHook();
void InstallFleetAutomationHooks();
void InstallMiningAutomationHooks();
void InstallDailyAutomationHooks();

void    ApplyPatches();
