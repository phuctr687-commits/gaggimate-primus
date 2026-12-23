#ifndef PRIMUS_BOARD_HOOKS_H
#define PRIMUS_BOARD_HOOKS_H

#ifdef PRIMUS_BOARD

#include <display/models/profile.h>

class PrimusControllerClient;
class PluginManager;
class Settings;

namespace PrimusBoardHooks {
void earlyInit(PrimusControllerClient &comms);
void beforeWifiInit();
void raiseSteamLevel(PrimusControllerClient &comms, Settings &settings, PluginManager *pluginManager);
void lowerSteamLevel(PrimusControllerClient &comms, Settings &settings, PluginManager *pluginManager);
Profile makeManualBrewProfile(PrimusControllerClient &comms, float targetTemp);
void applyManualTelemetryTargets(PrimusControllerClient &comms, float &targetPressure, float &targetFlow);
const char *manualProfileName(PrimusControllerClient &comms);
const char *manualProfileId(PrimusControllerClient &comms);
} // namespace PrimusBoardHooks

#endif // PRIMUS_BOARD

#endif // PRIMUS_BOARD_HOOKS_H
