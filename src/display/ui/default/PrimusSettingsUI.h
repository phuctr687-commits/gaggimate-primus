#pragma once

#include <lvgl.h>

class Controller;

class PrimusSettingsUI {
  public:
    static void loadAndApply(Controller *controller);
    static void attachToInfoScreen(lv_obj_t *infoScreen, Controller *controller);
    static void attachSteamLevelBadge(lv_obj_t *steamScreen, Controller *controller);
    static void updateSteamLevelBadge();
    static void openModal(Controller *controller);
    static void closeModal();
    static void setPumpGainLevel(Controller *controller, uint8_t level);
    static uint8_t getPumpGainLevel();
    static void setSteamLevel(Controller *controller, uint8_t level);
    static uint8_t getSteamLevel();
    static void setMaxBrewSec(Controller *controller, uint16_t sec);
    static uint16_t getMaxBrewSec();
    static void setFlowLimit(Controller *controller, bool enabled);
    static bool getFlowLimit();
    static void setSleepMin(Controller *controller, uint16_t min);
    static uint16_t getSleepMin();
    static void setCleanShots(Controller *controller, uint16_t shots);
    static uint16_t getCleanShots();

    // Machine model (0 = KD360X gear pump, 1 = KD360S dual vibratory pump) & tunable inner-loop PID
    static void setPrimusModel(Controller *controller, uint8_t model);
    static uint8_t getPrimusModel();
    static void setPidOverride(Controller *controller, bool enabled);
    static bool getPidOverride();
    static void setPidTunings(Controller *controller, float pressKp, float pressKi, float pressKd, float pressHighKi,
                              float flowKp, float flowKi, float flowKd, float flowMaxDuty, uint16_t pressSampleMs,
                              uint16_t flowSampleMs, uint16_t txIntervalMs);
    static float getPressKp();
    static float getPressKi();
    static float getPressKd();
    static float getPressHighKi();
    static float getFlowKp();
    static float getFlowKi();
    static float getFlowKd();
    static float getFlowMaxDuty();
    static uint16_t getPressSampleMs();
    static uint16_t getFlowSampleMs();
    static uint16_t getTxIntervalMs();
};
