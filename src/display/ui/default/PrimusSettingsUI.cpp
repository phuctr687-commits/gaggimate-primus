#include "PrimusSettingsUI.h"
#include "PrimusManualUI.h"
#include <Arduino.h>
#include <Preferences.h>
#include <algorithm>
#include <cstdio>
#include <display/core/Controller.h>
#include <display/core/process/BrewProcess.h>
#include <display/ui/default/eez/images.h>
#include <display/ui/default/eez/screens.h>
#include <display/ui/default/eez/ui.h>

namespace {
lv_obj_t *g_primusBtn = nullptr;
lv_obj_t *g_steamBadgeLbl = nullptr;
lv_obj_t *g_modalBg = nullptr;
Controller *g_ctrl = nullptr;

// Cleaning mode overlay state
lv_obj_t *g_cleanBg = nullptr;
lv_obj_t *g_cleanArc = nullptr;
lv_obj_t *g_cleanTitleLbl = nullptr;
lv_obj_t *g_cleanPhaseLbl = nullptr;
lv_obj_t *g_cleanTimerLbl = nullptr;
lv_obj_t *g_cleanHintLbl = nullptr;
lv_timer_t *g_cleanTimer = nullptr;
enum class CleanKind : uint8_t { None = 0, Grouphead, Steam };
CleanKind g_cleanKind = CleanKind::None;
unsigned long g_cleanStartMs = 0;
constexpr uint32_t GROUP_CLEAN_TOTAL_S = 90; // 5x10s pressurize + 4x10s drain
constexpr uint32_t STEAM_CLEAN_TOTAL_S = 30; // 30s steam wand flush

uint8_t g_steamLv = 4;       // 1..7 lv (KD360X/KD360S pulse table)
uint8_t g_pumpGainLv = 2;    // KD360X: 0=0.4x, 1=0.7x, 2=1.0x; KD360S: Ki 1.0/2.0/3.0
uint16_t g_maxBrewSec = 180; // 60, 120, 180, 300, 600, 0=Unlimited
bool g_flowLimit = true;
uint16_t g_sleepMin = 30;    // 0=Off, 15, 30, 60
uint16_t g_cleanShots = 100; // 0=Off, 50, 100, 200
uint8_t g_modelPref = 0;     // 0=Auto (NVS MachineInfo), 1=KD360X, 2=KD360S
uint8_t g_primusModel = 0;   // Effective model: 0=KD360X, 1=KD360S
bool g_pidOverride = false;
float g_pressKp = 3.0f;
float g_pressKi = 1.0f;
float g_pressKd = 0.0f;
float g_pressHighKi = 6.0f;
float g_flowKp = 3.0f;
float g_flowKi = 3.0f;
float g_flowKd = 0.15f;
float g_flowMaxDuty = 100.0f;
uint16_t g_pressSampleMs = 300;
uint16_t g_flowSampleMs = 500;
uint16_t g_txIntervalMs = 100;

lv_obj_t *g_modelValLbl = nullptr;
lv_obj_t *g_steamValLbl = nullptr;
lv_obj_t *g_pumpGainValLbl = nullptr;
lv_obj_t *g_maxBrewValLbl = nullptr;
lv_obj_t *g_flowValLbl = nullptr;
lv_obj_t *g_sleepValLbl = nullptr;
lv_obj_t *g_cleanValLbl = nullptr;

void closeCleanModal(bool stopHardware);
void openCleanModal();

void applyToController(Controller *ctrl) {
    if (!ctrl) {
        return;
    }
#ifdef PRIMUS_BOARD
    auto *client = ctrl->getClientController();
    if (client) {
        const auto pref = (g_modelPref == 1)
                              ? PrimusControllerClient::PrimusModelPref::KD360X
                              : ((g_modelPref == 2) ? PrimusControllerClient::PrimusModelPref::KD360S
                                                    : PrimusControllerClient::PrimusModelPref::Auto);
        client->setModelPref(pref);
        g_primusModel = (client->getPrimusModel() == PrimusControllerClient::PrimusModel::KD360S) ? 1 : 0;
        PrimusControllerClient::PrimusPidTuning tuning{};
        tuning.overrideEnabled = g_pidOverride;
        tuning.pressKp = g_pressKp;
        tuning.pressKi = g_pressKi;
        tuning.pressKd = g_pressKd;
        tuning.pressHighKi = g_pressHighKi;
        tuning.flowKp = g_flowKp;
        tuning.flowKi = g_flowKi;
        tuning.flowKd = g_flowKd;
        tuning.flowMaxDuty = g_flowMaxDuty;
        tuning.pressSampleMs = g_pressSampleMs;
        tuning.flowSampleMs = g_flowSampleMs;
        tuning.txIntervalMs = g_txIntervalMs;
        client->setPrimusPidTuning(tuning);
        client->setSteamPowerLevel(g_steamLv);
        client->setPumpGainLevel(g_pumpGainLv);
        client->setManualBrewMaxSec(g_maxBrewSec);
        client->setWaterFlowLimit(g_flowLimit);
        ctrl->getSettings().setTargetSteamTemp(static_cast<int>(client->getSteamIdleTargetC()));
    } else {
        ctrl->getSettings().setTargetSteamTemp(175);
    }
#else
    ctrl->getSettings().setTargetSteamTemp(175);
#endif
    ctrl->getSettings().setStandbyTimeout(g_sleepMin > 0 ? static_cast<int>(g_sleepMin) * 60 * 1000 : 0);
}

void refreshLabels() {
    char buf[32];
    bool eff360s = (g_primusModel == 1);
    const char *detectedName = "KD360X";
#ifdef PRIMUS_BOARD
    if (g_ctrl && g_ctrl->getClientController()) {
        auto *client = g_ctrl->getClientController();
        detectedName = (client->getDetectedModel() == PrimusControllerClient::PrimusModel::KD360S) ? "KD360S" : "KD360X";
        eff360s = (g_modelPref == 0)
                      ? (client->getDetectedModel() == PrimusControllerClient::PrimusModel::KD360S)
                      : (g_modelPref == 2);
    }
#endif
    if (g_modelValLbl) {
        if (g_modelPref == 0) {
            std::snprintf(buf, sizeof(buf), "Auto (%s)", detectedName);
            lv_label_set_text(g_modelValLbl, buf);
            lv_obj_set_style_text_color(g_modelValLbl, lv_color_hex(0x2ecc71), LV_PART_MAIN);
        } else if (g_modelPref == 2) {
            lv_label_set_text(g_modelValLbl, "KD360S");
            lv_obj_set_style_text_color(g_modelValLbl, lv_color_hex(0xf5b83d), LV_PART_MAIN);
        } else {
            lv_label_set_text(g_modelValLbl, "KD360X");
            lv_obj_set_style_text_color(g_modelValLbl, lv_color_hex(0x6bc5ff), LV_PART_MAIN);
        }
    }
    if (g_steamValLbl) {
        std::snprintf(buf, sizeof(buf), "Lv %u / 7", g_steamLv);
        lv_label_set_text(g_steamValLbl, buf);
    }
    if (g_pumpGainValLbl) {
        static const char *kGainNamesX[3] = {"Low (0.4x)", "Med (0.7x)", "High (1.0x)"};
        static const char *kGainNamesS[3] = {"Low (Ki 1.0)", "Med (Ki 2.0)", "High (Ki 3.0)"};
        static const uint32_t kGainColors[3] = {0x6bc5ff, 0x2ecc71, 0xf5b83d};
        const uint8_t idx = (g_pumpGainLv > 2) ? 2 : g_pumpGainLv;
        lv_label_set_text(g_pumpGainValLbl, eff360s ? kGainNamesS[idx] : kGainNamesX[idx]);
        lv_obj_set_style_text_color(g_pumpGainValLbl, lv_color_hex(kGainColors[idx]), LV_PART_MAIN);
    }
    if (g_maxBrewValLbl) {
        if (g_maxBrewSec == 0) {
            lv_label_set_text(g_maxBrewValLbl, "Unlimited");
        } else {
            std::snprintf(buf, sizeof(buf), "%u min", static_cast<unsigned>(g_maxBrewSec / 60));
            lv_label_set_text(g_maxBrewValLbl, buf);
        }
    }
    if (g_flowValLbl) {
        lv_label_set_text(g_flowValLbl, g_flowLimit ? "On" : "Off");
        lv_obj_set_style_text_color(g_flowValLbl, g_flowLimit ? lv_color_hex(0x2ecc71) : lv_color_hex(0xaaaaaa), LV_PART_MAIN);
    }
    if (g_sleepValLbl) {
        if (g_sleepMin == 0) {
            lv_label_set_text(g_sleepValLbl, "Off");
        } else {
            std::snprintf(buf, sizeof(buf), "%u min", g_sleepMin);
            lv_label_set_text(g_sleepValLbl, buf);
        }
    }
    if (g_cleanValLbl) {
        if (g_cleanShots == 0) {
            lv_label_set_text(g_cleanValLbl, "Off");
        } else {
            std::snprintf(buf, sizeof(buf), "%u shots", g_cleanShots);
            lv_label_set_text(g_cleanValLbl, buf);
        }
    }
}

void onModelCycle(lv_event_t *) {
    g_modelPref = (g_modelPref + 1) % 3;
    refreshLabels();
}
void onSteamStep(lv_event_t *) {
    g_steamLv = (g_steamLv % 7) + 1;
    refreshLabels();
}
void onPumpGainCycle(lv_event_t *) {
    g_pumpGainLv = (g_pumpGainLv + 1) % 3;
    refreshLabels();
}
void onMaxBrewCycle(lv_event_t *) {
    if (g_maxBrewSec == 60)
        g_maxBrewSec = 120;
    else if (g_maxBrewSec == 120)
        g_maxBrewSec = 180;
    else if (g_maxBrewSec == 180)
        g_maxBrewSec = 300;
    else if (g_maxBrewSec == 300)
        g_maxBrewSec = 600;
    else if (g_maxBrewSec == 600)
        g_maxBrewSec = 0;
    else
        g_maxBrewSec = 60;
    refreshLabels();
}
void onFlowToggle(lv_event_t *) {
    g_flowLimit = !g_flowLimit;
    refreshLabels();
}
void onSleepCycle(lv_event_t *) {
    if (g_sleepMin == 0)
        g_sleepMin = 15;
    else if (g_sleepMin == 15)
        g_sleepMin = 30;
    else if (g_sleepMin == 30)
        g_sleepMin = 60;
    else
        g_sleepMin = 0;
    refreshLabels();
}
void onCleanCycle(lv_event_t *) {
    if (g_cleanShots == 0)
        g_cleanShots = 50;
    else if (g_cleanShots == 50)
        g_cleanShots = 100;
    else if (g_cleanShots == 100)
        g_cleanShots = 200;
    else
        g_cleanShots = 0;
    refreshLabels();
}

void stopCleaningHardware() {
    if (!g_ctrl) {
        return;
    }
    if (g_cleanKind == CleanKind::Grouphead) {
        if (g_ctrl->isBrewActive()) {
            g_ctrl->deactivate();
        }
    } else if (g_cleanKind == CleanKind::Steam) {
#ifdef PRIMUS_BOARD
        if (auto *client = g_ctrl->getClientController()) {
            client->setSteamDispensing(false);
        }
#else
        if (g_ctrl->isWaterValveActive()) {
            g_ctrl->toggleWaterValve();
        }
#endif
    }
    g_cleanKind = CleanKind::None;
}

void cleanTickCb(lv_timer_t *) {
    if (!g_cleanBg || !lv_obj_is_valid(g_cleanBg) || !g_ctrl || g_cleanKind == CleanKind::None) {
        return;
    }
    const uint32_t elapsedS = static_cast<uint32_t>((millis() - g_cleanStartMs) / 1000UL);
    char buf[64];

    if (g_cleanKind == CleanKind::Grouphead) {
        const bool active = g_ctrl->isBrewActive();
        const uint32_t clamped = std::min(elapsedS, GROUP_CLEAN_TOTAL_S);
        const uint32_t rem = GROUP_CLEAN_TOTAL_S - clamped;
        if (g_cleanArc) {
            lv_arc_set_value(g_cleanArc, static_cast<int16_t>(clamped * 100 / GROUP_CLEAN_TOTAL_S));
        }
        std::snprintf(buf, sizeof(buf), "%u:%02u", static_cast<unsigned>(rem / 60), static_cast<unsigned>(rem % 60));
        if (g_cleanTimerLbl) {
            lv_label_set_text(g_cleanTimerLbl, buf);
        }
        const uint32_t cycle = std::min<uint32_t>(5, (elapsedS / 20) + 1);
        const bool draining = (elapsedS % 20) >= 10;
        if (!active && elapsedS >= 2) {
            if (g_cleanPhaseLbl) lv_label_set_text(g_cleanPhaseLbl, "Grouphead Clean Done");
            if (g_cleanHintLbl) lv_label_set_text(g_cleanHintLbl, "Remove blind basket & rinse");
            g_cleanKind = CleanKind::None;
            return;
        }
        std::snprintf(buf, sizeof(buf), "Cycle %u/5 · %s", static_cast<unsigned>(cycle),
                      draining ? "Draining" : "Backflushing");
        if (g_cleanPhaseLbl) lv_label_set_text(g_cleanPhaseLbl, buf);
        std::snprintf(buf, sizeof(buf), "%.1f bar · %.0f C", g_ctrl->getCurrentPressure(), g_ctrl->getCurrentTemp());
        if (g_cleanHintLbl) lv_label_set_text(g_cleanHintLbl, buf);
    } else if (g_cleanKind == CleanKind::Steam) {
        const uint32_t clamped = std::min(elapsedS, STEAM_CLEAN_TOTAL_S);
        const uint32_t rem = STEAM_CLEAN_TOTAL_S - clamped;
        if (g_cleanArc) {
            lv_arc_set_value(g_cleanArc, static_cast<int16_t>(clamped * 100 / STEAM_CLEAN_TOTAL_S));
        }
        std::snprintf(buf, sizeof(buf), "%u:%02u", static_cast<unsigned>(rem / 60), static_cast<unsigned>(rem % 60));
        if (g_cleanTimerLbl) {
            lv_label_set_text(g_cleanTimerLbl, buf);
        }
        if (elapsedS >= STEAM_CLEAN_TOTAL_S) {
            stopCleaningHardware();
            if (g_cleanPhaseLbl) lv_label_set_text(g_cleanPhaseLbl, "Steam Clean Done");
            if (g_cleanHintLbl) lv_label_set_text(g_cleanHintLbl, "Wipe steam wand");
            return;
        }
        std::snprintf(buf, sizeof(buf), "Purging Steam · %.0f C", g_ctrl->getCurrentSteamTemp());
        if (g_cleanPhaseLbl) lv_label_set_text(g_cleanPhaseLbl, buf);
        if (g_cleanHintLbl) lv_label_set_text(g_cleanHintLbl, "Aim wand into drip tray");
    }
}

void onCleanStopClicked(lv_event_t *) {
    closeCleanModal(true);
    openCleanModal();
}

void onCleanBackClicked(lv_event_t *) {
    Controller *ctrl = g_ctrl;
    closeCleanModal(true);
    if (ctrl) {
        PrimusSettingsUI::openModal(ctrl);
    }
}

void showCleanProgressView(const char *titleTxt, uint32_t accentHex) {
    if (!g_cleanBg || !lv_obj_is_valid(g_cleanBg)) {
        return;
    }
    lv_obj_clean(g_cleanBg);

    g_cleanArc = lv_arc_create(g_cleanBg);
    lv_obj_set_size(g_cleanArc, 436, 436);
    lv_obj_center(g_cleanArc);
    lv_arc_set_bg_angles(g_cleanArc, 135, 45);
    lv_arc_set_range(g_cleanArc, 0, 100);
    lv_arc_set_value(g_cleanArc, 0);
    lv_obj_remove_style(g_cleanArc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(g_cleanArc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(g_cleanArc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_cleanArc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_cleanArc, lv_color_hex(0x252830), LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_cleanArc, lv_color_hex(accentHex), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(g_cleanArc, true, LV_PART_INDICATOR);

    g_cleanTitleLbl = lv_label_create(g_cleanBg);
    lv_label_set_text(g_cleanTitleLbl, titleTxt);
    lv_obj_set_style_text_font(g_cleanTitleLbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_cleanTitleLbl, lv_color_hex(0xE8E8E8), 0);
    lv_obj_align(g_cleanTitleLbl, LV_ALIGN_TOP_MID, 0, 76);

    g_cleanTimerLbl = lv_label_create(g_cleanBg);
    lv_label_set_text(g_cleanTimerLbl, "0:00");
    lv_obj_set_style_text_font(g_cleanTimerLbl, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(g_cleanTimerLbl, lv_color_hex(accentHex), 0);
    lv_obj_align(g_cleanTimerLbl, LV_ALIGN_CENTER, 0, -24);

    g_cleanPhaseLbl = lv_label_create(g_cleanBg);
    lv_label_set_text(g_cleanPhaseLbl, "Preparing...");
    lv_obj_set_style_text_font(g_cleanPhaseLbl, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(g_cleanPhaseLbl, lv_color_white(), 0);
    lv_obj_align(g_cleanPhaseLbl, LV_ALIGN_CENTER, 0, 48);

    g_cleanHintLbl = lv_label_create(g_cleanBg);
    lv_label_set_text(g_cleanHintLbl, "");
    lv_obj_set_style_text_font(g_cleanHintLbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(g_cleanHintLbl, lv_color_hex(0x8E939E), 0);
    lv_obj_align(g_cleanHintLbl, LV_ALIGN_CENTER, 0, 82);

    lv_obj_t *stopBtn = lv_btn_create(g_cleanBg);
    lv_obj_set_size(stopBtn, 176, 48);
    lv_obj_align(stopBtn, LV_ALIGN_TOP_MID, 0, 356);
    lv_obj_set_style_radius(stopBtn, 24, 0);
    lv_obj_set_style_bg_color(stopBtn, lv_color_hex(0xEF4444), 0);
    lv_obj_set_style_shadow_width(stopBtn, 0, 0);
    lv_obj_add_event_cb(stopBtn, onCleanStopClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *sLbl = lv_label_create(stopBtn);
    lv_label_set_text(sLbl, LV_SYMBOL_STOP "  Stop");
    lv_obj_set_style_text_color(sLbl, lv_color_white(), 0);
    lv_obj_center(sLbl);

    if (!g_cleanTimer) {
        g_cleanTimer = lv_timer_create(cleanTickCb, 250, nullptr);
    }
    cleanTickCb(nullptr);
}

void onStartGroupClean(lv_event_t *) {
    if (!g_ctrl) return;
    if (g_ctrl->getMode() != MODE_BREW) {
        g_ctrl->setMode(MODE_BREW);
    }
#ifdef PRIMUS_BOARD
    if (auto *client = g_ctrl->getClientController()) {
        client->setManualControlMode(PrimusControllerClient::ManualControlMode::Off);
    }
#endif
    Profile prof{};
    prof.label = "Grouphead Clean";
    prof.type = "standard";
    prof.utility = true;
    prof.temperature = g_ctrl->getTargetTemp();
    for (int i = 0; i < 5; ++i) {
        Phase pPress{};
        pPress.name = "Backflush";
        pPress.phase = PhaseType::PHASE_TYPE_BREW;
        pPress.valve = 1;
        pPress.duration = 10.0;
        pPress.pumpIsSimple = true;
        pPress.pumpSimple = 100;
        prof.phases.push_back(pPress);
        if (i < 4) {
            Phase pDrain{};
            pDrain.name = "Drain";
            pDrain.phase = PhaseType::PHASE_TYPE_BREW;
            pDrain.valve = 0;
            pDrain.duration = 10.0;
            pDrain.pumpIsSimple = true;
            pDrain.pumpSimple = 0;
            prof.phases.push_back(pDrain);
        }
    }
    g_ctrl->clear();
    g_ctrl->startProcess(new BrewProcess(prof, ProcessTarget::TIME, 0.0));
    g_cleanKind = CleanKind::Grouphead;
    g_cleanStartMs = millis();
    showCleanProgressView("Grouphead Clean", 0xF5A623);
}

void onStartSteamClean(lv_event_t *) {
    if (!g_ctrl) return;
    if (g_ctrl->getMode() == MODE_STANDBY) {
        g_ctrl->deactivateStandby();
    }
    if (!g_ctrl->isSteamHeaterActive()) {
        g_ctrl->toggleSteamHeater();
    }
#ifdef PRIMUS_BOARD
    if (auto *client = g_ctrl->getClientController()) {
        client->setSteamDispensing(true);
    }
#else
    if (!g_ctrl->isWaterValveActive()) {
        g_ctrl->toggleWaterValve();
    }
#endif
    g_cleanKind = CleanKind::Steam;
    g_cleanStartMs = millis();
    showCleanProgressView("Steam Clean", 0x7B8CFF);
}

void closeCleanModal(bool stopHardware) {
    if (stopHardware) {
        stopCleaningHardware();
    }
    if (g_cleanTimer) {
        lv_timer_del(g_cleanTimer);
        g_cleanTimer = nullptr;
    }
    if (g_cleanBg && lv_obj_is_valid(g_cleanBg)) {
        lv_obj_del(g_cleanBg);
    }
    g_cleanBg = nullptr;
    g_cleanArc = nullptr;
    g_cleanTitleLbl = nullptr;
    g_cleanPhaseLbl = nullptr;
    g_cleanTimerLbl = nullptr;
    g_cleanHintLbl = nullptr;
}

void openCleanModal() {
    if (g_cleanBg && lv_obj_is_valid(g_cleanBg)) {
        return;
    }
    g_cleanBg = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_cleanBg, 480, 480);
    lv_obj_set_style_bg_color(g_cleanBg, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_cleanBg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_cleanBg, 0, 0);
    lv_obj_set_style_radius(g_cleanBg, 0, 0);
    lv_obj_set_style_pad_all(g_cleanBg, 0, 0);
    lv_obj_clear_flag(g_cleanBg, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *backBtn = lv_btn_create(g_cleanBg);
    lv_obj_set_size(backBtn, 56, 56);
    lv_obj_align(backBtn, LV_ALIGN_TOP_MID, 0, 42);
    lv_obj_set_style_radius(backBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(backBtn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(backBtn, 0, 0);
    lv_obj_set_style_shadow_width(backBtn, 0, 0);
    lv_obj_add_event_cb(backBtn, onCleanBackClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *backImg = lv_img_create(backBtn);
    lv_img_set_src(backImg, &img_angle_left_40x40);
    lv_obj_set_style_img_recolor_opa(backImg, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(backImg, lv_color_hex(0xC8CDD6), 0);
    lv_obj_center(backImg);

    lv_obj_t *title = lv_label_create(g_cleanBg);
    lv_label_set_text(title, "Cleaning Mode");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_34, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xE8E8E8), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 174);

    lv_obj_t *grpBtn = lv_btn_create(g_cleanBg);
    lv_obj_set_size(grpBtn, 148, 132);
    lv_obj_align(grpBtn, LV_ALIGN_TOP_MID, -88, 266);
    lv_obj_set_style_radius(grpBtn, 22, 0);
    lv_obj_set_style_bg_color(grpBtn, lv_color_hex(0x111318), 0);
    lv_obj_set_style_border_color(grpBtn, lv_color_hex(0x2A2D36), 0);
    lv_obj_set_style_border_width(grpBtn, 1, 0);
    lv_obj_set_style_shadow_width(grpBtn, 0, 0);
    lv_obj_set_style_pad_all(grpBtn, 0, 0);
    lv_obj_add_event_cb(grpBtn, onStartGroupClean, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *grpImg = lv_img_create(grpBtn);
    lv_img_set_src(grpImg, &img_mug_hot_alt_80x80);
    lv_obj_set_style_img_recolor_opa(grpImg, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(grpImg, lv_color_hex(0xE8E8E8), 0);
    lv_obj_align(grpImg, LV_ALIGN_TOP_MID, 0, 12);

    lv_obj_t *grpLbl = lv_label_create(grpBtn);
    lv_label_set_text(grpLbl, "Grouphead");
    lv_obj_set_style_text_color(grpLbl, lv_color_hex(0xE8E8E8), 0);
    lv_obj_align(grpLbl, LV_ALIGN_BOTTOM_MID, 0, -12);

    lv_obj_t *stmBtn = lv_btn_create(g_cleanBg);
    lv_obj_set_size(stmBtn, 148, 132);
    lv_obj_align(stmBtn, LV_ALIGN_TOP_MID, 88, 266);
    lv_obj_set_style_radius(stmBtn, 22, 0);
    lv_obj_set_style_bg_color(stmBtn, lv_color_hex(0x111318), 0);
    lv_obj_set_style_border_color(stmBtn, lv_color_hex(0x2A2D36), 0);
    lv_obj_set_style_border_width(stmBtn, 1, 0);
    lv_obj_set_style_shadow_width(stmBtn, 0, 0);
    lv_obj_set_style_pad_all(stmBtn, 0, 0);
    lv_obj_add_event_cb(stmBtn, onStartSteamClean, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *stmImg = lv_img_create(stmBtn);
    lv_img_set_src(stmImg, &img_wind_80x80);
    lv_obj_set_style_img_recolor_opa(stmImg, LV_OPA_COVER, 0);
    lv_obj_set_style_img_recolor(stmImg, lv_color_hex(0x7B8CFF), 0);
    lv_obj_align(stmImg, LV_ALIGN_TOP_MID, 0, 12);

    lv_obj_t *stmLbl = lv_label_create(stmBtn);
    lv_label_set_text(stmLbl, "Steam");
    lv_obj_set_style_text_color(stmLbl, lv_color_hex(0x7B8CFF), 0);
    lv_obj_align(stmLbl, LV_ALIGN_BOTTOM_MID, 0, -12);
}

void onCleanModeClicked(lv_event_t *) {
    PrimusSettingsUI::closeModal();
    openCleanModal();
}

void onSaveClicked(lv_event_t *) {
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUChar("model_pref", g_modelPref);
        if (g_modelPref == 1 || g_modelPref == 2) {
            prefs.putUChar("model", (g_modelPref == 2) ? 1 : 0);
        }
        prefs.putUChar("steam_lv", g_steamLv);
        prefs.putUChar("pump_gain", g_pumpGainLv);
        prefs.putUShort("max_brew_s", g_maxBrewSec);
        prefs.putBool("flow_lim", g_flowLimit);
        prefs.putUShort("sleep_m", g_sleepMin);
        prefs.putUShort("clean_s", g_cleanShots);
        prefs.end();
    }
    applyToController(g_ctrl);
    PrimusSettingsUI::closeModal();
}

void onCloseClicked(lv_event_t *) { PrimusSettingsUI::closeModal(); }
void onOpenClicked(lv_event_t *e) { PrimusSettingsUI::openModal(static_cast<Controller *>(lv_event_get_user_data(e))); }

lv_obj_t *makeSettingRow(lv_obj_t *parent, int y, lv_coord_t w, const char *title, lv_obj_t **valLblOut, lv_event_cb_t cb) {
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_set_size(row, w, 32);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x242424), LV_PART_MAIN);
    lv_obj_set_style_border_color(row, lv_color_hex(0x3a3a3a), LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(row, 12, LV_PART_MAIN);
    lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *t = lv_label_create(row);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t *v = lv_label_create(row);
    lv_obj_set_style_text_color(v, lv_color_hex(0x9ee0e0), LV_PART_MAIN);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -10, 0);
    *valLblOut = v;
    return row;
}
} // namespace

void PrimusSettingsUI::loadAndApply(Controller *controller) {
    g_ctrl = controller;
    Preferences prefs;
    if (prefs.begin("primus", true)) {
        g_steamLv = prefs.getUChar("steam_lv", 4);
        g_pumpGainLv = prefs.getUChar("pump_gain", 2);
        if (g_pumpGainLv > 2) {
            g_pumpGainLv = 2;
        }
        g_maxBrewSec = prefs.getUShort("max_brew_s", 180);
        g_flowLimit = prefs.getBool("flow_lim", true);
        g_sleepMin = prefs.getUShort("sleep_m", 30);
        g_cleanShots = prefs.getUShort("clean_s", 100);
        g_modelPref = prefs.getUChar("model_pref", 0);
        if (g_modelPref > 2) {
            g_modelPref = 0;
        }
        g_primusModel = prefs.getUChar("model", 0) == 1 ? 1 : 0;
        g_pidOverride = prefs.getBool("pid_ovr", false);
        const bool is360s = (g_primusModel == 1);
        g_pressKp = prefs.getFloat("p_kp", 3.0f);
        g_pressKi = prefs.getFloat("p_ki", is360s ? 0.8f : 1.0f);
        g_pressKd = prefs.getFloat("p_kd", 0.0f);
        g_pressHighKi = prefs.getFloat("p_hki", is360s ? 3.0f : 6.0f);
        g_flowKp = prefs.getFloat("f_kp", is360s ? 2.0f : 3.0f);
        g_flowKi = prefs.getFloat("f_ki", is360s ? 4.0f : 3.0f);
        g_flowKd = prefs.getFloat("f_kd", is360s ? 0.05f : 0.15f);
        g_flowMaxDuty = prefs.getFloat("f_max", is360s ? 60.0f : 100.0f);
        g_pressSampleMs = prefs.getUShort("p_ms", 300);
        g_flowSampleMs = prefs.getUShort("f_ms", 500);
        g_txIntervalMs = prefs.getUShort("tx_ms", 100);
        prefs.end();
    }
    if (controller && controller->getSettings().getStandbyTimeout() > 0 &&
        controller->getSettings().getStandbyTimeout() < 60000) {
        controller->getSettings().setStandbyTimeout(static_cast<int>(g_sleepMin) * 60 * 1000);
    }
    applyToController(controller);
}

void PrimusSettingsUI::attachToInfoScreen(lv_obj_t *infoScreen, Controller *controller) {
    if (!infoScreen || !controller) {
        return;
    }
    if (g_primusBtn && lv_obj_is_valid(g_primusBtn) && lv_obj_get_parent(g_primusBtn) == infoScreen) {
        return;
    }

    if (objects.obj22) lv_obj_set_pos(objects.obj22, 0, -164);
    if (objects.obj19) lv_obj_set_pos(objects.obj19, 0, -140);
    if (objects.obj20) lv_obj_set_pos(objects.obj20, 0, -108);
    if (objects.obj21) lv_obj_set_pos(objects.obj21, 1, -84);
    if (objects.obj23) lv_obj_set_pos(objects.obj23, 0, -52);
    if (objects.qrcode && objects.obj18) {
        const bool wasHidden = lv_obj_has_flag(objects.qrcode, LV_OBJ_FLAG_HIDDEN);
        lv_obj_del(objects.qrcode);
        const int themeIdx = eez_flow_get_selected_theme_index();
        lv_obj_t *qr = lv_qrcode_create(objects.obj18, 124, lv_color_hex(theme_colors[themeIdx][1]),
                                        lv_color_hex(theme_colors[themeIdx][0]));
        objects.qrcode = qr;
        lv_obj_set_pos(qr, 0, 32);
        lv_obj_set_size(qr, 124, 124);
        lv_obj_set_style_align(qr, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_qrcode_update(qr, "WIFI:S:GaggiMate;;;;", 20);
        if (wasHidden) {
            lv_obj_add_flag(qr, LV_OBJ_FLAG_HIDDEN);
        }
    }

    g_primusBtn = lv_btn_create(infoScreen);
    lv_obj_set_size(g_primusBtn, 134, 38);
    lv_obj_align(g_primusBtn, LV_ALIGN_BOTTOM_MID, -74, -92);
    lv_obj_set_style_radius(g_primusBtn, 19, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_primusBtn, lv_color_hex(0x3b4d63), LV_PART_MAIN);
    lv_obj_add_event_cb(g_primusBtn, onOpenClicked, LV_EVENT_CLICKED, controller);

    lv_obj_t *lbl = lv_label_create(g_primusBtn);
    lv_label_set_text(lbl, LV_SYMBOL_SETTINGS "  Primus");
    lv_obj_center(lbl);

    lv_obj_t *manualBtn = lv_btn_create(infoScreen);
    lv_obj_set_size(manualBtn, 134, 38);
    lv_obj_align(manualBtn, LV_ALIGN_BOTTOM_MID, 74, -92);
    lv_obj_set_style_radius(manualBtn, 19, LV_PART_MAIN);
    lv_obj_set_style_bg_color(manualBtn, lv_color_hex(0x132c3d), LV_PART_MAIN);
    lv_obj_set_style_border_width(manualBtn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(manualBtn, lv_color_hex(0x2ec4ff), LV_PART_MAIN);
    lv_obj_add_event_cb(
        manualBtn,
        [](lv_event_t *e) {
            if (auto *ctrl = static_cast<Controller *>(lv_event_get_user_data(e))) {
                PrimusManualUI::open(ctrl);
            }
        },
        LV_EVENT_CLICKED, controller);
    lv_obj_t *mlbl = lv_label_create(manualBtn);
    lv_label_set_text(mlbl, LV_SYMBOL_PLAY "  Manual");
    lv_obj_set_style_text_color(mlbl, lv_color_hex(0x7ce4ff), LV_PART_MAIN);
    lv_obj_center(mlbl);
}

void PrimusSettingsUI::attachSteamLevelBadge(lv_obj_t *steamScreen, Controller *controller) {
    if (!steamScreen || !controller) {
        return;
    }
    g_ctrl = controller;
    if (!g_steamBadgeLbl || !lv_obj_is_valid(g_steamBadgeLbl) || lv_obj_get_parent(g_steamBadgeLbl) != steamScreen) {
        g_steamBadgeLbl = lv_label_create(steamScreen);
        lv_obj_set_style_text_color(g_steamBadgeLbl, lv_color_hex(0x6bc5ff), LV_PART_MAIN);
        lv_obj_align(g_steamBadgeLbl, LV_ALIGN_TOP_MID, 0, 276);
    }
    updateSteamLevelBadge();
}

void PrimusSettingsUI::updateSteamLevelBadge() {
    if (!g_steamBadgeLbl || !lv_obj_is_valid(g_steamBadgeLbl) || !g_ctrl) {
        return;
    }
#ifdef PRIMUS_BOARD
    auto *client = g_ctrl->getClientController();
    char buf[48];
    if (client) {
        std::snprintf(buf, sizeof(buf), "Steam Lv %u/7 · %s", client->getSteamPowerLevel(),
                      client->isSteamDispensing() ? "Active" : "Ready");
        lv_label_set_text(g_steamBadgeLbl, buf);
    }
#endif
}

void PrimusSettingsUI::openModal(Controller *controller) {
    if (g_modalBg && lv_obj_is_valid(g_modalBg)) {
        return;
    }
    g_ctrl = controller;
#ifdef PRIMUS_BOARD
    if (controller && controller->getClientController()) {
        g_steamLv = controller->getClientController()->getSteamPowerLevel();
    }
#endif
    g_modalBg = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_modalBg, 480, 480);
    lv_obj_set_style_bg_color(g_modalBg, lv_color_hex(0x101010), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_modalBg, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_modalBg, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(g_modalBg, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(g_modalBg, 0, LV_PART_MAIN);
    lv_obj_clear_flag(g_modalBg, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(g_modalBg);
    lv_label_set_text(title, LV_SYMBOL_SETTINGS "  Primus Hardware Settings");
    lv_obj_set_style_text_color(title, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 26);

    makeSettingRow(g_modalBg, 60, 276, "Model", &g_modelValLbl, onModelCycle);
    makeSettingRow(g_modalBg, 98, 320, "Steam Level", &g_steamValLbl, onSteamStep);
    makeSettingRow(g_modalBg, 136, 348, "Reaction Time", &g_pumpGainValLbl, onPumpGainCycle);
    makeSettingRow(g_modalBg, 174, 358, "Max Brew Time", &g_maxBrewValLbl, onMaxBrewCycle);
    makeSettingRow(g_modalBg, 212, 354, "Flow Limit", &g_flowValLbl, onFlowToggle);
    makeSettingRow(g_modalBg, 250, 336, "Auto Sleep", &g_sleepValLbl, onSleepCycle);
    makeSettingRow(g_modalBg, 288, 304, "Clean Alert", &g_cleanValLbl, onCleanCycle);

    lv_obj_t *cleanBtn = lv_btn_create(g_modalBg);
    lv_obj_set_size(cleanBtn, 132, 36);
    lv_obj_align(cleanBtn, LV_ALIGN_TOP_MID, -74, 342);
    lv_obj_set_style_radius(cleanBtn, 18, LV_PART_MAIN);
    lv_obj_set_style_bg_color(cleanBtn, lv_color_hex(0x2a8f8f), LV_PART_MAIN);
    lv_obj_add_event_cb(cleanBtn, onCleanModeClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *cleanLbl = lv_label_create(cleanBtn);
    lv_label_set_text(cleanLbl, LV_SYMBOL_REFRESH "  Clean");
    lv_obj_center(cleanLbl);

    lv_obj_t *saveBtn = lv_btn_create(g_modalBg);
    lv_obj_set_size(saveBtn, 132, 36);
    lv_obj_align(saveBtn, LV_ALIGN_TOP_MID, 74, 342);
    lv_obj_set_style_radius(saveBtn, 18, LV_PART_MAIN);
    lv_obj_set_style_bg_color(saveBtn, lv_color_hex(0x2e9e5b), LV_PART_MAIN);
    lv_obj_add_event_cb(saveBtn, onSaveClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *sLbl = lv_label_create(saveBtn);
    lv_label_set_text(sLbl, LV_SYMBOL_SAVE "  Save");
    lv_obj_center(sLbl);

    lv_obj_t *closeBtn = lv_btn_create(g_modalBg);
    lv_obj_set_size(closeBtn, 42, 42);
    lv_obj_align(closeBtn, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_set_style_radius(closeBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(closeBtn, lv_color_hex(0x333333), LV_PART_MAIN);
    lv_obj_add_event_cb(closeBtn, onCloseClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *cLbl = lv_label_create(closeBtn);
    lv_label_set_text(cLbl, LV_SYMBOL_CLOSE);
    lv_obj_center(cLbl);

    refreshLabels();
}

void PrimusSettingsUI::closeModal() {
    if (g_modalBg && lv_obj_is_valid(g_modalBg)) {
        lv_obj_del(g_modalBg);
    }
    g_modalBg = nullptr;
    g_modelValLbl = nullptr;
    g_steamValLbl = nullptr;
    g_pumpGainValLbl = nullptr;
    g_maxBrewValLbl = nullptr;
    g_flowValLbl = nullptr;
    g_sleepValLbl = nullptr;
    g_cleanValLbl = nullptr;
}

void PrimusSettingsUI::setPumpGainLevel(Controller *controller, uint8_t level) {
    g_pumpGainLv = (level > 2) ? 2 : level;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUChar("pump_gain", g_pumpGainLv);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
uint8_t PrimusSettingsUI::getPumpGainLevel() { return g_pumpGainLv; }

void PrimusSettingsUI::setSteamLevel(Controller *controller, uint8_t level) {
    g_steamLv = (level < 1) ? 1 : (level > 7 ? 7 : level);
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUChar("steam_lv", g_steamLv);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
    updateSteamLevelBadge();
}
uint8_t PrimusSettingsUI::getSteamLevel() { return g_steamLv; }

void PrimusSettingsUI::setMaxBrewSec(Controller *controller, uint16_t sec) {
    g_maxBrewSec = (sec > 3600) ? 3600 : sec;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUShort("max_brew_s", g_maxBrewSec);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
uint16_t PrimusSettingsUI::getMaxBrewSec() { return g_maxBrewSec; }

void PrimusSettingsUI::setFlowLimit(Controller *controller, bool enabled) {
    g_flowLimit = enabled;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putBool("flow_lim", g_flowLimit);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
bool PrimusSettingsUI::getFlowLimit() { return g_flowLimit; }

void PrimusSettingsUI::setSleepMin(Controller *controller, uint16_t min) {
    g_sleepMin = (min > 240) ? 240 : min;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUShort("sleep_m", g_sleepMin);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
uint16_t PrimusSettingsUI::getSleepMin() { return g_sleepMin; }

void PrimusSettingsUI::setCleanShots(Controller *controller, uint16_t shots) {
    g_cleanShots = (shots > 1000) ? 1000 : shots;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUShort("clean_s", g_cleanShots);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
uint16_t PrimusSettingsUI::getCleanShots() { return g_cleanShots; }

void PrimusSettingsUI::setPrimusModel(Controller *controller, uint8_t model) {
    g_primusModel = (model == 1) ? 1 : 0;
    g_modelPref = (g_primusModel == 1) ? 2 : 1;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putUChar("model", g_primusModel);
        prefs.putUChar("model_pref", g_modelPref);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
    refreshLabels();
}
uint8_t PrimusSettingsUI::getPrimusModel() { return g_primusModel; }

void PrimusSettingsUI::setPidOverride(Controller *controller, bool enabled) {
    g_pidOverride = enabled;
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putBool("pid_ovr", g_pidOverride);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
}
bool PrimusSettingsUI::getPidOverride() { return g_pidOverride; }

void PrimusSettingsUI::setPidTunings(Controller *controller, float pressKp, float pressKi, float pressKd, float pressHighKi,
                                     float flowKp, float flowKi, float flowKd, float flowMaxDuty, uint16_t pressSampleMs,
                                     uint16_t flowSampleMs, uint16_t txIntervalMs) {
    g_pressKp = std::clamp(pressKp, 0.1f, 20.0f);
    g_pressKi = std::clamp(pressKi, 0.0f, 20.0f);
    g_pressKd = std::clamp(pressKd, 0.0f, 5.0f);
    g_pressHighKi = std::clamp(pressHighKi, 0.0f, 20.0f);
    g_flowKp = std::clamp(flowKp, 0.1f, 20.0f);
    g_flowKi = std::clamp(flowKi, 0.0f, 20.0f);
    g_flowKd = std::clamp(flowKd, 0.0f, 5.0f);
    g_flowMaxDuty = std::clamp(flowMaxDuty, 20.0f, 100.0f);
    g_pressSampleMs = std::clamp<uint16_t>(pressSampleMs, 50, 1000);
    g_flowSampleMs = std::clamp<uint16_t>(flowSampleMs, 50, 1000);
    g_txIntervalMs = std::clamp<uint16_t>(txIntervalMs, 40, 200);
    Preferences prefs;
    if (prefs.begin("primus", false)) {
        prefs.putFloat("p_kp", g_pressKp);
        prefs.putFloat("p_ki", g_pressKi);
        prefs.putFloat("p_kd", g_pressKd);
        prefs.putFloat("p_hki", g_pressHighKi);
        prefs.putFloat("f_kp", g_flowKp);
        prefs.putFloat("f_ki", g_flowKi);
        prefs.putFloat("f_kd", g_flowKd);
        prefs.putFloat("f_max", g_flowMaxDuty);
        prefs.putUShort("p_ms", g_pressSampleMs);
        prefs.putUShort("f_ms", g_flowSampleMs);
        prefs.putUShort("tx_ms", g_txIntervalMs);
        prefs.end();
    }
    applyToController(controller ? controller : g_ctrl);
}

float PrimusSettingsUI::getPressKp() {
    return g_pidOverride ? g_pressKp : ((g_primusModel == 1) ? 2.0f : 3.0f);
}
float PrimusSettingsUI::getPressKi() {
    return g_pidOverride ? g_pressKi : ((g_primusModel == 1) ? 0.7f : 1.0f);
}
float PrimusSettingsUI::getPressKd() {
    return g_pidOverride ? g_pressKd : ((g_primusModel == 1) ? 0.25f : 0.0f);
}
float PrimusSettingsUI::getPressHighKi() {
    if (g_pidOverride) return g_pressHighKi;
    if (g_primusModel == 1) return (g_pumpGainLv == 0) ? 0.8f : ((g_pumpGainLv == 1) ? 1.2f : 1.6f);
    return 6.0f;
}
float PrimusSettingsUI::getFlowKp() {
    return g_pidOverride ? g_flowKp : ((g_primusModel == 1) ? 1.8f : 3.0f);
}
float PrimusSettingsUI::getFlowKi() {
    return g_pidOverride ? g_flowKi : ((g_primusModel == 1) ? 2.0f : 3.0f);
}
float PrimusSettingsUI::getFlowKd() {
    return g_pidOverride ? g_flowKd : ((g_primusModel == 1) ? 0.35f : 0.15f);
}
float PrimusSettingsUI::getFlowMaxDuty() { return g_pidOverride ? g_flowMaxDuty : 100.0f; }
uint16_t PrimusSettingsUI::getPressSampleMs() {
    return g_pidOverride ? g_pressSampleMs : static_cast<uint16_t>((g_primusModel == 1) ? 100 : 300);
}
uint16_t PrimusSettingsUI::getFlowSampleMs() {
    return g_pidOverride ? g_flowSampleMs : static_cast<uint16_t>((g_primusModel == 1) ? 250 : 500);
}
uint16_t PrimusSettingsUI::getTxIntervalMs() { return g_txIntervalMs; }
