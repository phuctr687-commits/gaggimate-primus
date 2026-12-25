#include "PrimusOverlayUI.h"

#ifdef PRIMUS_BOARD

#include "PrimusSettingsUI.h"
#include <display/core/Controller.h>
#include <lvgl.h>

namespace PrimusOverlayUI {

void onPanelReady(Controller *controller) {
    PrimusSettingsUI::loadAndApply(controller);

    // Boot-time open-source / non-commercial / redistribution liability notice (auto-dismisses after 6 s or on tap)
    static lv_obj_t *s_bootNoticeBox = nullptr;
    static lv_timer_t *s_bootNoticeTimer = nullptr;
    auto dismissBootNotice = []() {
        if (s_bootNoticeTimer) {
            lv_timer_del(s_bootNoticeTimer);
            s_bootNoticeTimer = nullptr;
        }
        if (s_bootNoticeBox && lv_obj_is_valid(s_bootNoticeBox)) {
            lv_obj_del(s_bootNoticeBox);
        }
        s_bootNoticeBox = nullptr;
    };
    dismissBootNotice();

    s_bootNoticeBox = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_bootNoticeBox, 356, 210);
    lv_obj_center(s_bootNoticeBox);
    lv_obj_set_style_bg_color(s_bootNoticeBox, lv_color_hex(0x14171c), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_bootNoticeBox, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_bootNoticeBox, lv_color_hex(0xf59e0b), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_bootNoticeBox, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(s_bootNoticeBox, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_bootNoticeBox, 16, LV_PART_MAIN);
    lv_obj_clear_flag(s_bootNoticeBox, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(s_bootNoticeBox);
    lv_label_set_text(title, LV_SYMBOL_WARNING "  OPEN-SOURCE FIRMWARE");
    lv_obj_set_style_text_color(title, lv_color_hex(0xfbbf24), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t *body = lv_label_create(s_bootNoticeBox);
    lv_label_set_text(body,
                      "Free & open-source. Non-commercial use ONLY.\n"
                      "Commercial use is strictly prohibited.\n"
                      "Do NOT build or redistribute binaries casually.\n"
                      "Builder / distributor assumes ALL liability.");
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(body, 320);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(body, lv_color_hex(0xe5e7eb), LV_PART_MAIN);
    lv_obj_align(body, LV_ALIGN_CENTER, 0, -4);

    lv_obj_t *okBtn = lv_btn_create(s_bootNoticeBox);
    lv_obj_set_size(okBtn, 110, 34);
    lv_obj_align(okBtn, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(okBtn, 17, LV_PART_MAIN);
    lv_obj_set_style_bg_color(okBtn, lv_color_hex(0xd97706), LV_PART_MAIN);
    lv_obj_add_event_cb(
        okBtn,
        [](lv_event_t *) {
            if (s_bootNoticeTimer) {
                lv_timer_del(s_bootNoticeTimer);
                s_bootNoticeTimer = nullptr;
            }
            if (s_bootNoticeBox && lv_obj_is_valid(s_bootNoticeBox)) {
                lv_obj_del(s_bootNoticeBox);
            }
            s_bootNoticeBox = nullptr;
        },
        LV_EVENT_CLICKED, nullptr);
    lv_obj_t *okLbl = lv_label_create(okBtn);
    lv_label_set_text(okLbl, "OK");
    lv_obj_center(okLbl);

    s_bootNoticeTimer = lv_timer_create(
        [](lv_timer_t *t) {
            if (s_bootNoticeBox && lv_obj_is_valid(s_bootNoticeBox)) {
                lv_obj_del(s_bootNoticeBox);
            }
            s_bootNoticeBox = nullptr;
            s_bootNoticeTimer = nullptr;
            lv_timer_del(t);
        },
        6000, nullptr);
}

void updateAlerts(Controller *controller, int mode) {
    // On-screen top-layer alert popup for water tank empty (visible even during active brew or Classic UI)
    static bool s_prevTankEmpty = false;
    static lv_obj_t *s_waterAlertBox = nullptr;
    const bool tankEmptyNow = controller->hasTankLevel() && !controller->isTankLevelOK();
    if (tankEmptyNow && !s_prevTankEmpty) {
        if (!s_waterAlertBox || !lv_obj_is_valid(s_waterAlertBox)) {
            s_waterAlertBox = lv_obj_create(lv_layer_top());
            lv_obj_set_size(s_waterAlertBox, 320, 176);
            lv_obj_center(s_waterAlertBox);
            lv_obj_set_style_bg_color(s_waterAlertBox, lv_color_hex(0x1b1414), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(s_waterAlertBox, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_color(s_waterAlertBox, lv_color_hex(0xe53935), LV_PART_MAIN);
            lv_obj_set_style_border_width(s_waterAlertBox, 3, LV_PART_MAIN);
            lv_obj_set_style_radius(s_waterAlertBox, 20, LV_PART_MAIN);
            lv_obj_clear_flag(s_waterAlertBox, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *title = lv_label_create(s_waterAlertBox);
            lv_label_set_text(title, LV_SYMBOL_WARNING "  Water Tank Empty");
            lv_obj_set_style_text_color(title, lv_color_hex(0xff6b6b), LV_PART_MAIN);
            lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

            lv_obj_t *body = lv_label_create(s_waterAlertBox);
            lv_label_set_text(body, "Brew & heaters paused.\nPlease refill the water tank.");
            lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_set_style_text_color(body, lv_color_white(), LV_PART_MAIN);
            lv_obj_align(body, LV_ALIGN_CENTER, 0, -4);

            lv_obj_t *okBtn = lv_btn_create(s_waterAlertBox);
            lv_obj_set_size(okBtn, 120, 38);
            lv_obj_align(okBtn, LV_ALIGN_BOTTOM_MID, 0, -10);
            lv_obj_set_style_radius(okBtn, 19, LV_PART_MAIN);
            lv_obj_set_style_bg_color(okBtn, lv_color_hex(0xe53935), LV_PART_MAIN);
            lv_obj_add_event_cb(
                okBtn,
                [](lv_event_t *) {
                    if (s_waterAlertBox && lv_obj_is_valid(s_waterAlertBox)) {
                        lv_obj_del(s_waterAlertBox);
                    }
                    s_waterAlertBox = nullptr;
                },
                LV_EVENT_CLICKED, nullptr);
            lv_obj_t *okLbl = lv_label_create(okBtn);
            lv_label_set_text(okLbl, "OK");
            lv_obj_center(okLbl);
        }
    } else if (!tankEmptyNow && s_prevTankEmpty) {
        if (s_waterAlertBox && lv_obj_is_valid(s_waterAlertBox)) {
            lv_obj_del(s_waterAlertBox);
        }
        s_waterAlertBox = nullptr;
    }
    s_prevTankEmpty = tankEmptyNow;

    // On-screen top-layer hardware/safety fault popup (power-board fault codes + ESP32 safeguards)
    using FaultCode = PrimusControllerClient::PrimusFaultCode;
    static FaultCode s_prevFault = FaultCode::None;
    static lv_obj_t *s_faultAlertBox = nullptr;
    auto *primusClient = controller->getClientController();
    const FaultCode activeFault = primusClient ? primusClient->getActiveFault() : FaultCode::None;
    if (activeFault != s_prevFault) {
        if (s_faultAlertBox && lv_obj_is_valid(s_faultAlertBox)) {
            lv_obj_del(s_faultAlertBox);
        }
        s_faultAlertBox = nullptr;
        if (activeFault != FaultCode::None) {
            if (activeFault == FaultCode::SevereOverheat ||
                activeFault == FaultCode::BoilerEmptyOverheat || activeFault == FaultCode::AcError) {
                controller->deactivate();
            }
            const char *fTitle = LV_SYMBOL_WARNING "  Hardware Fault";
            const char *fBody = "Machine halted for safety.\nPlease inspect hardware.";
            switch (activeFault) {
            case FaultCode::AcError:
                fTitle = LV_SYMBOL_WARNING "  AC Power Error (AC ERR)";
                fBody = "AC mains / zero-cross fault.\nUnplug and inspect power supply.";
                break;
            case FaultCode::BoilerEmptyOverheat:
                fTitle = LV_SYMBOL_WARNING "  Overheat (Boiler Empty)";
                fBody = "Boiler empty & >= 150C!\nUnplug power immediately.";
                break;
            case FaultCode::BoilerNtcError:
                fTitle = LV_SYMBOL_WARNING "  Coffee Boiler NTC Error";
                fBody = "Boiler heater disabled.\nCheck boiler NTC sensor.";
                break;
            case FaultCode::GroupNtcError:
                fTitle = LV_SYMBOL_WARNING "  Group Head NTC Error";
                fBody = "Group heater disabled.\nCheck group head NTC sensor.";
                break;
            case FaultCode::SteamNtcError:
                fTitle = LV_SYMBOL_WARNING "  Steam Heater NTC Error";
                fBody = "Steam heater disabled.\nCheck steam NTC sensor.";
                break;
            case FaultCode::BoilerHeaterFail:
                fTitle = LV_SYMBOL_WARNING "  Coffee Boiler Error";
                fBody = "Fail to Heat Normally.\nCheck heater element & SSR.";
                break;
            case FaultCode::SteamHeaterFail:
                fTitle = LV_SYMBOL_WARNING "  Steam Heater Error";
                fBody = "Fail to Heat Normally.\nSteam heating halted.";
                break;
            case FaultCode::GroupHeaterFail:
                fTitle = LV_SYMBOL_WARNING "  Group Head Heater Error";
                fBody = "Fail to Heat Normally.\nGroup heating halted.";
                break;
            case FaultCode::SevereOverheat:
                fTitle = LV_SYMBOL_WARNING "  Severe Overheat Lockout";
                fBody = "Temperature above safe limit!\nUnplug power if temp keeps rising.";
                break;
            case FaultCode::BoilerFillFailed:
                fTitle = LV_SYMBOL_WARNING "  Boiler Fill Timeout";
                fBody = "Not full before timeout; heater locked.\nCheck tank, waterline & level probe.";
                break;
            case FaultCode::LinkLost:
                fTitle = LV_SYMBOL_WARNING "  Power Board Link Lost";
                fBody = "UART heartbeat timeout.\nOutputs cut; check cable.";
                break;
            default:
                break;
            }

            s_faultAlertBox = lv_obj_create(lv_layer_top());
            lv_obj_set_size(s_faultAlertBox, 350, 196);
            lv_obj_center(s_faultAlertBox);
            lv_obj_set_style_bg_color(s_faultAlertBox, lv_color_hex(0x1b1111), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(s_faultAlertBox, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_color(s_faultAlertBox, lv_color_hex(0xe53935), LV_PART_MAIN);
            lv_obj_set_style_border_width(s_faultAlertBox, 3, LV_PART_MAIN);
            lv_obj_set_style_radius(s_faultAlertBox, 20, LV_PART_MAIN);
            lv_obj_clear_flag(s_faultAlertBox, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *title = lv_label_create(s_faultAlertBox);
            lv_label_set_text(title, fTitle);
            lv_obj_set_style_text_color(title, lv_color_hex(0xff5252), LV_PART_MAIN);
            lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

            lv_obj_t *body = lv_label_create(s_faultAlertBox);
            lv_label_set_text(body, fBody);
            lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_set_style_text_color(body, lv_color_white(), LV_PART_MAIN);
            lv_obj_align(body, LV_ALIGN_CENTER, 0, -2);

            lv_obj_t *okBtn = lv_btn_create(s_faultAlertBox);
            lv_obj_set_size(okBtn, 128, 38);
            lv_obj_align(okBtn, LV_ALIGN_BOTTOM_MID, 0, -10);
            lv_obj_set_style_radius(okBtn, 19, LV_PART_MAIN);
            lv_obj_set_style_bg_color(okBtn, lv_color_hex(0xe53935), LV_PART_MAIN);
            lv_obj_add_event_cb(
                okBtn,
                [](lv_event_t *e) {
                    auto *ctrl = static_cast<Controller *>(lv_event_get_user_data(e));
                    if (ctrl && ctrl->getClientController()) {
                        ctrl->getClientController()->clearDismissableFault();
                    }
                    if (s_faultAlertBox && lv_obj_is_valid(s_faultAlertBox)) {
                        lv_obj_del(s_faultAlertBox);
                    }
                    s_faultAlertBox = nullptr;
                },
                LV_EVENT_CLICKED, controller);
            lv_obj_t *okLbl = lv_label_create(okBtn);
            lv_label_set_text(okLbl, "OK");
            lv_obj_center(okLbl);
        }
        s_prevFault = activeFault;
    }

    // Post-brew paddle reset reminder: if profile finished while paddle is still pushed forward,
    // show a sleek amber pill until the user returns the paddle to rest (<10% travel).
    static lv_obj_t *s_paddleResetPill = nullptr;
    static uint32_t s_paddleNeedResetSinceMs = 0;
    const bool paddleStillForward = primusClient && primusClient->isPaddleEnabled() &&
                                    primusClient->isPaddleBrewActive() &&
                                    !controller->isActive() && mode != MODE_STANDBY &&
                                    activeFault == FaultCode::None && !tankEmptyNow;
    const uint32_t nowMs = millis();
    bool showPaddleReset = false;
    if (paddleStillForward) {
        if (s_paddleNeedResetSinceMs == 0) {
            s_paddleNeedResetSinceMs = nowMs;
        } else if ((nowMs - s_paddleNeedResetSinceMs) >= 400u) {
            showPaddleReset = true;
        }
    } else {
        s_paddleNeedResetSinceMs = 0;
    }
    if (showPaddleReset) {
        if (!s_paddleResetPill || !lv_obj_is_valid(s_paddleResetPill)) {
            s_paddleResetPill = lv_obj_create(lv_layer_top());
            lv_obj_set_size(s_paddleResetPill, 224, 48);
            lv_obj_align(s_paddleResetPill, LV_ALIGN_BOTTOM_MID, 0, -56);
            lv_obj_set_style_bg_color(s_paddleResetPill, lv_color_hex(0x261c0a), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(s_paddleResetPill, LV_OPA_90, LV_PART_MAIN);
            lv_obj_set_style_border_color(s_paddleResetPill, lv_color_hex(0xf59e0b), LV_PART_MAIN);
            lv_obj_set_style_border_width(s_paddleResetPill, 2, LV_PART_MAIN);
            lv_obj_set_style_radius(s_paddleResetPill, 24, LV_PART_MAIN);
            lv_obj_clear_flag(s_paddleResetPill, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_clear_flag(s_paddleResetPill, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t *lbl = lv_label_create(s_paddleResetPill);
            lv_label_set_text(lbl, LV_SYMBOL_WARNING "  Reset Paddle");
            lv_obj_set_style_text_color(lbl, lv_color_hex(0xfcd34d), LV_PART_MAIN);
            lv_obj_center(lbl);
        }
    } else if (s_paddleResetPill) {
        if (lv_obj_is_valid(s_paddleResetPill)) {
            lv_obj_del(s_paddleResetPill);
        }
        s_paddleResetPill = nullptr;
    }
}

} // namespace PrimusOverlayUI

#endif // PRIMUS_BOARD
