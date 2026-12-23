#include "PrimusManualUI.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <display/core/Controller.h>
#include <display/core/process/BrewProcess.h>

#ifdef PRIMUS_BOARD

namespace {

constexpr int CHART_POINTS = 120; // 30s @ 250ms
constexpr int DIAL_RADIUS_NUM = 198;
constexpr int MAX_DIAL_NUMS = 10; // 0..9

Controller *g_ctrl = nullptr;
lv_obj_t *g_overlay = nullptr;
lv_timer_t *g_timer = nullptr;

// Overlay widgets
lv_obj_t *g_arc = nullptr;
lv_obj_t *g_dialNums[MAX_DIAL_NUMS]{};
lv_obj_t *g_modePill = nullptr;
lv_obj_t *g_modeLbl = nullptr;
lv_obj_t *g_metaLbl = nullptr;
lv_obj_t *g_realValLbl = nullptr;
lv_obj_t *g_realUnitLbl = nullptr;
lv_obj_t *g_targetPill = nullptr;
lv_obj_t *g_targetLbl = nullptr;
lv_obj_t *g_scalePill = nullptr;
lv_obj_t *g_scaleLbl = nullptr;
lv_obj_t *g_chart = nullptr;
lv_chart_series_t *g_serTarget = nullptr;
lv_chart_series_t *g_serReal = nullptr;
lv_chart_series_t *g_serAux = nullptr;
lv_chart_series_t *g_serScaleFlow = nullptr;
lv_obj_t *g_legTargetLbl = nullptr;
lv_obj_t *g_legPressLbl = nullptr;
lv_obj_t *g_legFlowLbl = nullptr;
lv_obj_t *g_legScaleLbl = nullptr;
lv_obj_t *g_legAuxLbl = nullptr;
lv_obj_t *g_switchBtn = nullptr;
lv_obj_t *g_switchLbl = nullptr;
lv_obj_t *g_actionBtn = nullptr;
lv_obj_t *g_actionLbl = nullptr;

bool g_isFlowMode = false; // false = 0..9 bar (0.1 step), true = 0..8 ml/s (0.1 step)
bool g_wasBrewing = false;
uint32_t g_brewStartMs = 0;
uint32_t g_lastChartMs = 0;
float g_liveScaleWeight = 0.0f;
float g_lastElapsedS = 0.0f;
float g_lastShotWeightG = 0.0f;

void resetChart() {
    if (!g_chart) return;
    lv_chart_set_all_value(g_chart, g_serTarget, LV_CHART_POINT_NONE);
    lv_chart_set_all_value(g_chart, g_serReal, LV_CHART_POINT_NONE);
    lv_chart_set_all_value(g_chart, g_serAux, LV_CHART_POINT_NONE);
    if (g_serScaleFlow) lv_chart_set_all_value(g_chart, g_serScaleFlow, LV_CHART_POINT_NONE);
    lv_chart_refresh(g_chart);
}

void onChartDrawPartBegin(lv_event_t *e) {
    auto *dsc = lv_event_get_draw_part_dsc(e);
    if (!dsc || dsc->part != LV_PART_ITEMS || !dsc->line_dsc) return;
    if (dsc->sub_part_ptr == g_serTarget) {
        dsc->line_dsc->dash_width = 5;
        dsc->line_dsc->dash_gap = 4;
        dsc->line_dsc->width = 2;
        dsc->line_dsc->opa = LV_OPA_80;
    } else if (dsc->sub_part_ptr == g_serReal) {
        dsc->line_dsc->dash_width = 0;
        dsc->line_dsc->dash_gap = 0;
        dsc->line_dsc->width = 3;
    } else {
        dsc->line_dsc->dash_width = 0;
        dsc->line_dsc->dash_gap = 0;
        dsc->line_dsc->width = 2;
    }
}

void updateDialDigitsLayout() {
    const int maxInt = g_isFlowMode ? 8 : 9;
    for (int i = 0; i < MAX_DIAL_NUMS; ++i) {
        if (!g_dialNums[i]) continue;
        if (i > maxInt) {
            lv_obj_add_flag(g_dialNums[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(g_dialNums[i], LV_OBJ_FLAG_HIDDEN);
        const float deg = 135.0f + (static_cast<float>(i) / static_cast<float>(maxInt)) * 270.0f;
        const float rad = deg * (3.14159265f / 180.0f);
        const int x = static_cast<int>(std::lround(DIAL_RADIUS_NUM * std::cos(rad)));
        const int y = static_cast<int>(std::lround(DIAL_RADIUS_NUM * std::sin(rad)));
        lv_obj_align(g_dialNums[i], LV_ALIGN_CENTER, x, y);
        char buf[4];
        std::snprintf(buf, sizeof(buf), "%d", i);
        lv_label_set_text(g_dialNums[i], buf);
    }
    if (g_arc) {
        const int maxSteps = g_isFlowMode ? 80 : 90;
        lv_arc_set_range(g_arc, 0, maxSteps);
    }
    if (g_chart) {
        const int yMax = g_isFlowMode ? 85 : 95;
        lv_chart_set_range(g_chart, LV_CHART_AXIS_PRIMARY_Y, 0, yMax);
        const lv_color_t cTarget = g_isFlowMode ? lv_color_hex(0x7dffb3) : lv_color_hex(0x70d6ff);
        const lv_color_t cReal   = g_isFlowMode ? lv_color_hex(0x2ecc71) : lv_color_hex(0x2da0ff);
        const lv_color_t cAux    = g_isFlowMode ? lv_color_hex(0x2da0ff) : lv_color_hex(0x2ecc71);
        lv_chart_set_series_color(g_chart, g_serTarget, cTarget);
        lv_chart_set_series_color(g_chart, g_serReal, cReal);
        lv_chart_set_series_color(g_chart, g_serAux, cAux);
        if (g_serScaleFlow) {
            lv_chart_set_series_color(g_chart, g_serScaleFlow, lv_color_hex(0xc37dff));
        }
    }
    if (g_legTargetLbl) {
        lv_obj_set_style_text_color(g_legTargetLbl, g_isFlowMode ? lv_color_hex(0x7dffb3) : lv_color_hex(0x70d6ff), LV_PART_MAIN);
    }
    if (g_legAuxLbl) {
        lv_obj_set_style_text_color(g_legAuxLbl, g_isFlowMode ? lv_color_hex(0x4aa3ff) : lv_color_hex(0x3ddc84), LV_PART_MAIN);
    }
    if (g_realUnitLbl) {
        lv_label_set_text(g_realUnitLbl, g_isFlowMode ? "ml/s" : "bar");
    }
    if (g_switchLbl) {
        lv_label_set_text(g_switchLbl, g_isFlowMode ? "To Press" : "To Flow");
    }
    const lv_color_t accent = g_isFlowMode ? lv_color_hex(0x2ecc71) : lv_color_hex(0x00c8ff);
    if (g_arc) {
        lv_obj_set_style_arc_color(g_arc, accent, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(g_arc, accent, LV_PART_KNOB);
    }
    if (g_targetPill) {
        lv_obj_set_style_border_color(g_targetPill, accent, LV_PART_MAIN);
    }
    if (g_targetLbl) {
        lv_obj_set_style_text_color(g_targetLbl, g_isFlowMode ? lv_color_hex(0x7dffb3) : lv_color_hex(0x4de0ff), LV_PART_MAIN);
    }
}

void applyManualModeToClient() {
    if (!g_ctrl) return;
    if (auto *client = g_ctrl->getClientController()) {
        client->setManualControlMode(g_isFlowMode ? PrimusControllerClient::ManualControlMode::Flow
                                                  : PrimusControllerClient::ManualControlMode::Pressure);
    }
}

void onArcChanged(lv_event_t *) {
    if (!g_ctrl || !g_arc) return;
    auto *client = g_ctrl->getClientController();
    if (!client) return;
    const int step = lv_arc_get_value(g_arc);
    client->setManualQuantizedStep(step);
    if (step > 0 && !g_ctrl->isActive()) {
        g_ctrl->activate(true);
    } else if (step == 0 && g_ctrl->isActive()) {
        g_ctrl->deactivate();
        g_ctrl->clear();
    }
}

void onSwitchModeClicked(lv_event_t *) {
    if (!g_ctrl) return;
    const bool brewing = g_ctrl->isActive();
    g_isFlowMode = !g_isFlowMode;
    applyManualModeToClient();
    updateDialDigitsLayout();
    if (!brewing) {
        resetChart();
    }
}

void onActionClicked(lv_event_t *) {
    if (!g_ctrl) return;
    if (g_ctrl->isActive()) {
        g_ctrl->deactivate();
        g_ctrl->clear();
        if (auto *client = g_ctrl->getClientController()) {
            client->setManualQuantizedStep(0);
        }
    } else {
        PrimusManualUI::close();
    }
}

void onRefreshTimer(lv_timer_t *) {
    if (!g_overlay || !g_ctrl) return;
    auto *client = g_ctrl->getClientController();
    if (!client) return;

    const bool brewing = g_ctrl->isActive() && g_ctrl->getProcess() && g_ctrl->getProcess()->getType() == MODE_BREW;
    const bool inPreinf = brewing && client->isManualPreinfusionActive();

    if (brewing && !g_wasBrewing) {
        resetChart();
        g_brewStartMs = millis();
        g_lastChartMs = 0;
        g_lastElapsedS = 0.0f;
        g_lastShotWeightG = 0.0f;
    }
    g_wasBrewing = brewing;

    const float cp = std::max(0.0f, g_ctrl->getCurrentPressure());
    const float pf = std::max(0.0f, g_ctrl->getCurrentPumpFlow());
    const float tempC = g_ctrl->getCurrentTemp();
#ifdef GAGGIMATE_SIM
    const bool scaleOk = true;
#else
    const bool scaleOk = g_ctrl->isScaleSourceHealthy(g_ctrl->getEffectiveScaleSource());
#endif
    float weightG = scaleOk ? g_liveScaleWeight : g_lastShotWeightG;
    float scaleFlowGs = 0.0f;
    float elapsedS = g_lastElapsedS;
    if (brewing) {
        auto *bp = static_cast<BrewProcess *>(g_ctrl->getProcess());
        if (bp) {
            if (scaleOk || bp->currentVolume > 0.0) {
                weightG = static_cast<float>(bp->currentVolume);
                g_lastShotWeightG = weightG;
            }
            scaleFlowGs = std::clamp(static_cast<float>(bp->volumetricRateCalculator.getRate() * 1000.0), 0.0f, 20.0f);
        }
        if (g_brewStartMs > 0) {
            elapsedS = static_cast<float>(millis() - g_brewStartMs) / 1000.0f;
            g_lastElapsedS = elapsedS;
        }
    }

    const int step = client->getManualQuantizedStep();
    const float manualTarget = static_cast<float>(step) * PrimusControllerClient::MANUAL_STEP;
    const float activeTarget = inPreinf ? (g_isFlowMode ? g_ctrl->getTargetFlow() : g_ctrl->getTargetPressure())
                                        : manualTarget;
    const float primaryReal = g_isFlowMode ? pf : cp;
    const float auxReal     = g_isFlowMode ? cp : pf;

    if (g_arc && !lv_obj_has_state(g_arc, LV_STATE_PRESSED)) {
        const int maxSteps = g_isFlowMode ? 80 : 90;
        const int dispStep = std::clamp(static_cast<int>(std::lround(activeTarget * 10.0f)), 0, maxSteps);
        lv_arc_set_value(g_arc, dispStep);
    }

    const int maxInt = g_isFlowMode ? 8 : 9;
    const int nearestInt = static_cast<int>(std::lround(activeTarget));
    const lv_color_t activeCol = g_isFlowMode ? lv_color_hex(0x6bffa8) : lv_color_hex(0x4de0ff);
    for (int i = 0; i <= maxInt; ++i) {
        if (!g_dialNums[i]) continue;
        if (i == nearestInt && activeTarget > 0.05f) {
            lv_obj_set_style_text_color(g_dialNums[i], lv_color_hex(0xffffff), LV_PART_MAIN);
            lv_obj_set_style_text_font(g_dialNums[i], &lv_font_montserrat_20, LV_PART_MAIN);
        } else if (static_cast<float>(i) <= activeTarget + 0.01f && activeTarget > 0.05f) {
            lv_obj_set_style_text_color(g_dialNums[i], activeCol, LV_PART_MAIN);
            lv_obj_set_style_text_font(g_dialNums[i], &lv_font_montserrat_16, LV_PART_MAIN);
        } else {
            lv_obj_set_style_text_color(g_dialNums[i], lv_color_hex(0x5a6473), LV_PART_MAIN);
            lv_obj_set_style_text_font(g_dialNums[i], &lv_font_montserrat_14, LV_PART_MAIN);
        }
    }

    if (g_modePill && g_modeLbl) {
        if (g_isFlowMode) {
            lv_label_set_text(g_modeLbl, "Manual Flow  |  0.1");
            lv_obj_set_style_bg_color(g_modePill, lv_color_hex(0x102d1e), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_modePill, lv_color_hex(0x2ecc71), LV_PART_MAIN);
            lv_obj_set_style_text_color(g_modeLbl, lv_color_hex(0x7dffb3), LV_PART_MAIN);
        } else {
            lv_label_set_text(g_modeLbl, "Manual Press  |  0.1");
            lv_obj_set_style_bg_color(g_modePill, lv_color_hex(0x122636), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_modePill, lv_color_hex(0x2b7cb3), LV_PART_MAIN);
            lv_obj_set_style_text_color(g_modeLbl, lv_color_hex(0x7cd4ff), LV_PART_MAIN);
        }
    }

    if (g_metaLbl) {
        char mbuf[48];
        std::snprintf(mbuf, sizeof(mbuf), "%.0f C  |  %.1f s", tempC, elapsedS);
        lv_label_set_text(g_metaLbl, mbuf);
    }

    if (g_scalePill && g_scaleLbl) {
        char sbuf[48];
        if (scaleOk) {
            std::snprintf(sbuf, sizeof(sbuf), "Scale %.1f g | %.1f g/s", weightG, scaleFlowGs);
            lv_obj_set_style_bg_color(g_scalePill, lv_color_hex(0x211430), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_scalePill, lv_color_hex(0xb370ff), LV_PART_MAIN);
            lv_obj_set_style_text_color(g_scaleLbl, lv_color_hex(0xe5c4ff), LV_PART_MAIN);
        } else {
            std::snprintf(sbuf, sizeof(sbuf), "Scale %.1f g (Off)", weightG);
            lv_obj_set_style_bg_color(g_scalePill, lv_color_hex(0x161920), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_scalePill, lv_color_hex(0x3a4250), LV_PART_MAIN);
            lv_obj_set_style_text_color(g_scaleLbl, lv_color_hex(0x8892a2), LV_PART_MAIN);
        }
        lv_label_set_text(g_scaleLbl, sbuf);
    }

    if (g_realValLbl) {
        char rbuf[16];
        std::snprintf(rbuf, sizeof(rbuf), "%.1f", primaryReal);
        lv_label_set_text(g_realValLbl, rbuf);
    }
    if (g_targetLbl) {
        char tbuf[24];
        std::snprintf(tbuf, sizeof(tbuf), "Set %.1f", activeTarget);
        lv_label_set_text(g_targetLbl, tbuf);
    }
    if (g_legAuxLbl) {
        char abuf[32];
        if (g_isFlowMode) {
            std::snprintf(abuf, sizeof(abuf), "P %.1fbar", auxReal);
        } else {
            std::snprintf(abuf, sizeof(abuf), "F %.1fml/s", auxReal);
        }
        lv_label_set_text(g_legAuxLbl, abuf);
    }

    if (g_actionBtn && g_actionLbl) {
        if (brewing) {
            lv_label_set_text(g_actionLbl, "Stop");
            lv_obj_set_style_bg_color(g_actionBtn, lv_color_hex(0xb52626), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_actionBtn, lv_color_hex(0xe85050), LV_PART_MAIN);
        } else {
            lv_label_set_text(g_actionLbl, "Back");
            lv_obj_set_style_bg_color(g_actionBtn, lv_color_hex(0x232a35), LV_PART_MAIN);
            lv_obj_set_style_border_color(g_actionBtn, lv_color_hex(0x465264), LV_PART_MAIN);
        }
    }

    const uint32_t now = millis();
    if (brewing && (now - g_lastChartMs >= 250u)) {
        g_lastChartMs = now;
        const int yMax = g_isFlowMode ? 85 : 95;
        const lv_coord_t yT = static_cast<lv_coord_t>(std::clamp(static_cast<int>(std::lround(activeTarget * 10.0f)), 0, yMax));
        const lv_coord_t yR = static_cast<lv_coord_t>(std::clamp(static_cast<int>(std::lround(primaryReal * 10.0f)), 0, yMax));
        const lv_coord_t yA = static_cast<lv_coord_t>(std::clamp(static_cast<int>(std::lround(auxReal * 10.0f)), 0, yMax));
        const lv_coord_t yS = static_cast<lv_coord_t>(std::clamp(static_cast<int>(std::lround(scaleFlowGs * 10.0f)), 0, yMax));
        lv_chart_set_next_value(g_chart, g_serTarget, yT);
        lv_chart_set_next_value(g_chart, g_serReal, yR);
        lv_chart_set_next_value(g_chart, g_serAux, yA);
        if (g_serScaleFlow) {
            lv_chart_set_next_value(g_chart, g_serScaleFlow, scaleOk ? yS : LV_CHART_POINT_NONE);
        }
    }
}

} // namespace

void PrimusManualUI::setLiveScaleWeight(float weightG) {
    g_liveScaleWeight = weightG;
}

void PrimusManualUI::open(Controller *controller) {
    if (!controller) return;
    g_ctrl = controller;
    if (g_overlay && lv_obj_is_valid(g_overlay)) {
        return;
    }

    if (controller->getMode() != MODE_BREW) {
        controller->setMode(MODE_BREW);
    }
    applyManualModeToClient();

    g_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_overlay, 480, 480);
    lv_obj_center(g_overlay);
    lv_obj_set_style_radius(g_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_overlay, lv_color_hex(0x0b0d10), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_overlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(g_overlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(g_overlay, LV_OBJ_FLAG_SCROLLABLE);

    // 270-degree outer circular dial arc (0.1-step quantization)
    g_arc = lv_arc_create(g_overlay);
    lv_obj_set_size(g_arc, 456, 456);
    lv_obj_center(g_arc);
    lv_arc_set_rotation(g_arc, 135);
    lv_arc_set_bg_angles(g_arc, 0, 270);
    lv_arc_set_range(g_arc, 0, 90);
    lv_arc_set_value(g_arc, 0);
    lv_obj_set_style_arc_width(g_arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_arc, lv_color_hex(0x232933), LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(g_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(g_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(g_arc, 5, LV_PART_KNOB);
    lv_obj_set_style_border_width(g_arc, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(g_arc, lv_color_hex(0xffffff), LV_PART_KNOB);
    lv_obj_add_event_cb(g_arc, onArcChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    for (int i = 0; i < MAX_DIAL_NUMS; ++i) {
        g_dialNums[i] = lv_label_create(g_overlay);
        lv_obj_set_style_text_font(g_dialNums[i], &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_set_style_text_color(g_dialNums[i], lv_color_hex(0x5a6473), LV_PART_MAIN);
    }

    g_modePill = lv_obj_create(g_overlay);
    lv_obj_set_size(g_modePill, 192, 28);
    lv_obj_align(g_modePill, LV_ALIGN_CENTER, 0, -158);
    lv_obj_set_style_radius(g_modePill, 14, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_modePill, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(g_modePill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(g_modePill, LV_OBJ_FLAG_SCROLLABLE);
    g_modeLbl = lv_label_create(g_modePill);
    lv_obj_set_style_text_font(g_modeLbl, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_center(g_modeLbl);

    g_metaLbl = lv_label_create(g_overlay);
    lv_obj_set_style_text_font(g_metaLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_metaLbl, lv_color_hex(0xb4bcc8), LV_PART_MAIN);
    lv_obj_align(g_metaLbl, LV_ALIGN_CENTER, 0, -128);
    lv_label_set_text(g_metaLbl, "92 C  |  0.0 s");

    g_realValLbl = lv_label_create(g_overlay);
    lv_obj_set_width(g_realValLbl, 96);
    lv_obj_set_style_text_align(g_realValLbl, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_font(g_realValLbl, &lv_font_montserrat_34, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_realValLbl, lv_color_hex(0xffffff), LV_PART_MAIN);
    lv_obj_align(g_realValLbl, LV_ALIGN_CENTER, -94, -90);
    lv_label_set_text(g_realValLbl, "0.0");

    g_realUnitLbl = lv_label_create(g_overlay);
    lv_obj_set_style_text_font(g_realUnitLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_realUnitLbl, lv_color_hex(0x8c96a6), LV_PART_MAIN);
    lv_obj_align(g_realUnitLbl, LV_ALIGN_CENTER, -24, -84);
    lv_label_set_text(g_realUnitLbl, "bar");

    g_targetPill = lv_obj_create(g_overlay);
    lv_obj_set_size(g_targetPill, 108, 34);
    lv_obj_align(g_targetPill, LV_ALIGN_CENTER, 66, -90);
    lv_obj_set_style_radius(g_targetPill, 11, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_targetPill, lv_color_hex(0x0e2a3a), LV_PART_MAIN);
    lv_obj_set_style_border_width(g_targetPill, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(g_targetPill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(g_targetPill, LV_OBJ_FLAG_SCROLLABLE);
    g_targetLbl = lv_label_create(g_targetPill);
    lv_obj_set_style_text_font(g_targetLbl, &lv_font_montserrat_18, LV_PART_MAIN);
    lv_obj_center(g_targetLbl);
    lv_label_set_text(g_targetLbl, "Set 0.0");

    g_chart = lv_chart_create(g_overlay);
    lv_obj_set_size(g_chart, 336, 126);
    lv_obj_align(g_chart, LV_ALIGN_CENTER, 0, -2);
    lv_chart_set_type(g_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(g_chart, CHART_POINTS);
    lv_chart_set_update_mode(g_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(g_chart, 4, 5);
    lv_obj_set_style_bg_color(g_chart, lv_color_hex(0x11151b), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(g_chart, lv_color_hex(0x28313e), LV_PART_MAIN);
    lv_obj_set_style_border_width(g_chart, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(g_chart, 10, LV_PART_MAIN);
    lv_obj_set_style_line_color(g_chart, lv_color_hex(0x1f2630), LV_PART_MAIN);
    lv_obj_set_style_size(g_chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(g_chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(g_chart, 6, LV_PART_MAIN);

    g_serTarget    = lv_chart_add_series(g_chart, lv_color_hex(0x70d6ff), LV_CHART_AXIS_PRIMARY_Y);
    g_serReal      = lv_chart_add_series(g_chart, lv_color_hex(0x2da0ff), LV_CHART_AXIS_PRIMARY_Y);
    g_serAux       = lv_chart_add_series(g_chart, lv_color_hex(0x2ecc71), LV_CHART_AXIS_PRIMARY_Y);
    g_serScaleFlow = lv_chart_add_series(g_chart, lv_color_hex(0xc37dff), LV_CHART_AXIS_PRIMARY_Y);
    lv_obj_add_event_cb(g_chart, onChartDrawPartBegin, LV_EVENT_DRAW_PART_BEGIN, nullptr);

    lv_obj_t *legRow = lv_obj_create(g_chart);
    lv_obj_set_size(legRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(legRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(legRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(legRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(legRow, 7, LV_PART_MAIN);
    lv_obj_set_flex_flow(legRow, LV_FLEX_FLOW_ROW);
    lv_obj_clear_flag(legRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(legRow, LV_ALIGN_TOP_LEFT, 2, -1);

    auto makeLeg = [&](const char *txt, uint32_t hexCol) {
        lv_obj_t *l = lv_label_create(legRow);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_set_style_text_color(l, lv_color_hex(hexCol), LV_PART_MAIN);
        return l;
    };
    g_legTargetLbl = makeLeg("--Set", 0x70d6ff);
    g_legPressLbl  = makeLeg("-P",    0x2da0ff);
    g_legFlowLbl   = makeLeg("-F",    0x2ecc71);
    g_legScaleLbl  = makeLeg("-Cup",  0xc37dff);

    g_legAuxLbl = lv_label_create(g_chart);
    lv_label_set_text(g_legAuxLbl, "F 0.0ml/s");
    lv_obj_set_style_text_font(g_legAuxLbl, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_legAuxLbl, lv_color_hex(0x3ddc84), LV_PART_MAIN);
    lv_obj_align(g_legAuxLbl, LV_ALIGN_TOP_RIGHT, -2, -1);

    g_scalePill = lv_obj_create(g_overlay);
    lv_obj_set_size(g_scalePill, 236, 30);
    lv_obj_align(g_scalePill, LV_ALIGN_CENTER, 0, 82);
    lv_obj_set_style_radius(g_scalePill, 15, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_scalePill, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(g_scalePill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(g_scalePill, LV_OBJ_FLAG_SCROLLABLE);
    g_scaleLbl = lv_label_create(g_scalePill);
    lv_obj_set_style_text_font(g_scaleLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_center(g_scaleLbl);
    lv_label_set_text(g_scaleLbl, "Scale 0.0 g | 0.0 g/s");

    g_switchBtn = lv_btn_create(g_overlay);
    lv_obj_set_size(g_switchBtn, 108, 36);
    lv_obj_align(g_switchBtn, LV_ALIGN_CENTER, -60, 124);
    lv_obj_set_style_radius(g_switchBtn, 18, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_switchBtn, lv_color_hex(0x1c222b), LV_PART_MAIN);
    lv_obj_set_style_border_width(g_switchBtn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(g_switchBtn, lv_color_hex(0x3b4758), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(g_switchBtn, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(g_switchBtn, onSwitchModeClicked, LV_EVENT_CLICKED, nullptr);
    g_switchLbl = lv_label_create(g_switchBtn);
    lv_obj_set_style_text_font(g_switchLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_switchLbl, lv_color_hex(0xd8e0ec), LV_PART_MAIN);
    lv_obj_center(g_switchLbl);

    g_actionBtn = lv_btn_create(g_overlay);
    lv_obj_set_size(g_actionBtn, 108, 36);
    lv_obj_align(g_actionBtn, LV_ALIGN_CENTER, 60, 124);
    lv_obj_set_style_radius(g_actionBtn, 18, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_actionBtn, lv_color_hex(0x232a35), LV_PART_MAIN);
    lv_obj_set_style_border_width(g_actionBtn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(g_actionBtn, lv_color_hex(0x465264), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(g_actionBtn, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(g_actionBtn, onActionClicked, LV_EVENT_CLICKED, nullptr);
    g_actionLbl = lv_label_create(g_actionBtn);
    lv_obj_set_style_text_font(g_actionLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_actionLbl, lv_color_hex(0xffffff), LV_PART_MAIN);
    lv_obj_center(g_actionLbl);

    updateDialDigitsLayout();
    resetChart();
    g_wasBrewing = false;
    g_lastChartMs = 0;
    g_lastElapsedS = 0.0f;
    g_lastShotWeightG = 0.0f;

    g_timer = lv_timer_create(onRefreshTimer, 100, nullptr);
    onRefreshTimer(g_timer);
}

void PrimusManualUI::close() {
    if (g_timer) {
        lv_timer_del(g_timer);
        g_timer = nullptr;
    }
    if (g_overlay && lv_obj_is_valid(g_overlay)) {
        lv_obj_del(g_overlay);
    }
    g_overlay = nullptr;
    g_arc = nullptr;
    for (auto &n : g_dialNums) n = nullptr;
    g_modePill = g_modeLbl = g_metaLbl = nullptr;
    g_realValLbl = g_realUnitLbl = g_targetPill = g_targetLbl = g_scalePill = g_scaleLbl = nullptr;
    g_chart = g_legTargetLbl = g_legPressLbl = g_legFlowLbl = g_legScaleLbl = g_legAuxLbl = nullptr;
    g_switchBtn = g_switchLbl = g_actionBtn = g_actionLbl = nullptr;
    g_serTarget = g_serReal = g_serAux = g_serScaleFlow = nullptr;

    if (g_ctrl) {
        if (auto *client = g_ctrl->getClientController()) {
            client->setManualControlMode(PrimusControllerClient::ManualControlMode::Off);
        }
        if (g_ctrl->isActive()) {
            g_ctrl->deactivate();
        }
        g_ctrl->clear();
    }
}

bool PrimusManualUI::isOpen() { return g_overlay != nullptr && lv_obj_is_valid(g_overlay); }

#else

void PrimusManualUI::setLiveScaleWeight(float) {}
void PrimusManualUI::open(Controller *) {}
void PrimusManualUI::close() {}
bool PrimusManualUI::isOpen() { return false; }

#endif
