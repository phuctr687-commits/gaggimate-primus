#include "PrimusBoardHooks.h"

#ifdef PRIMUS_BOARD

#include "PluginManager.h"
#include "PrimusControllerClient.h"
#include "Settings.h"

#if !defined(GAGGIMATE_SIM)
#include <Arduino.h>
#include <WiFi.h>
#endif

namespace PrimusBoardHooks {

void earlyInit(PrimusControllerClient &comms) {
#if !defined(GAGGIMATE_SIM)
    // Pull LCD backlight (GPIO 41, active HIGH) LOW immediately on boot to prevent power-on flash
    pinMode(41, OUTPUT);
    digitalWrite(41, LOW);
    // Start Primus power-board UART1 keepalive BEFORE LittleFS / LCD / WiFi init
    // so the power board never times out and cuts power during boot.
    comms.startEarlyKeepalive(2, 1);
#else
    (void)comms;
#endif
}

void beforeWifiInit() {
#if !defined(GAGGIMATE_SIM)
    // Keep ESP-IDF WiFi config in RAM only so GaggiMate never overwrites stock KD360S
    // nvs.net80211 or consumes the tight 20KB factory NVS partition.
    WiFi.persistent(false);
#endif
}

void raiseSteamLevel(PrimusControllerClient &comms, Settings &settings, PluginManager *pluginManager) {
    uint8_t lv = comms.getSteamPowerLevel();
    if (lv < PrimusControllerClient::STEAM_LEVEL_MAX)
        lv++;
    comms.setSteamPowerLevel(lv);
    const float idleTemp = comms.getSteamIdleTargetC();
    const float temp = comms.isSteamDispensing() ? comms.getSteamActiveTargetC() : idleTemp;
    settings.setTargetSteamTemp(static_cast<int>(idleTemp));
    pluginManager->trigger("boiler:targetSteamTemperature:change", "value", temp);
}

void lowerSteamLevel(PrimusControllerClient &comms, Settings &settings, PluginManager *pluginManager) {
    uint8_t lv = comms.getSteamPowerLevel();
    if (lv > PrimusControllerClient::STEAM_LEVEL_MIN)
        lv--;
    comms.setSteamPowerLevel(lv);
    const float idleTemp = comms.getSteamIdleTargetC();
    const float temp = comms.isSteamDispensing() ? comms.getSteamActiveTargetC() : idleTemp;
    settings.setTargetSteamTemp(static_cast<int>(idleTemp));
    pluginManager->trigger("boiler:targetSteamTemperature:change", "value", temp);
}

Profile makeManualBrewProfile(PrimusControllerClient &comms, float targetTemp) {
    const auto mMode = comms.getManualControlMode();
    Profile manualProf{};
    manualProf.label = (mMode == PrimusControllerClient::ManualControlMode::Flow ||
                        mMode == PrimusControllerClient::ManualControlMode::ConstFlow)
                           ? "Manual Flow"
                           : "Manual Pressure";
    manualProf.type = "standard";
    manualProf.temperature = targetTemp;
    Phase ph{};
    ph.name = "Manual";
    ph.phase = PhaseType::PHASE_TYPE_BREW;
    ph.valve = 1;
    ph.duration = comms.getEffectiveManualBrewDurationS();
    ph.pumpIsSimple = true;
    ph.pumpSimple = 100;
    manualProf.phases.push_back(ph);
    return manualProf;
}

void applyManualTelemetryTargets(PrimusControllerClient &comms, float &targetPressure, float &targetFlow) {
    const auto mMode = comms.getManualControlMode();
    if (mMode == PrimusControllerClient::ManualControlMode::Off) {
        return;
    }
    const float mVal = comms.getManualTargetValue();
    if (mMode == PrimusControllerClient::ManualControlMode::Pressure ||
        mMode == PrimusControllerClient::ManualControlMode::ConstPressure) {
        targetPressure = mVal;
        targetFlow = comms.getWaterFlowLimit() ? comms.getManualFlowCap() : 0.0f;
    } else if (mMode == PrimusControllerClient::ManualControlMode::Flow ||
               mMode == PrimusControllerClient::ManualControlMode::ConstFlow) {
        targetFlow = mVal;
        targetPressure = 9.5f;
    }
}

const char *manualProfileName(PrimusControllerClient &comms) {
    const auto mMode = comms.getManualControlMode();
    if (mMode == PrimusControllerClient::ManualControlMode::Flow ||
        mMode == PrimusControllerClient::ManualControlMode::ConstFlow) {
        return "Manual Flow";
    }
    if (mMode == PrimusControllerClient::ManualControlMode::Pressure ||
        mMode == PrimusControllerClient::ManualControlMode::ConstPressure) {
        return "Manual Pressure";
    }
    return nullptr;
}

const char *manualProfileId(PrimusControllerClient &comms) {
    const auto mMode = comms.getManualControlMode();
    if (mMode == PrimusControllerClient::ManualControlMode::Flow ||
        mMode == PrimusControllerClient::ManualControlMode::ConstFlow) {
        return "manual-flow";
    }
    if (mMode == PrimusControllerClient::ManualControlMode::Pressure ||
        mMode == PrimusControllerClient::ManualControlMode::ConstPressure) {
        return "manual-pressure";
    }
    return nullptr;
}

} // namespace PrimusBoardHooks

#endif // PRIMUS_BOARD
