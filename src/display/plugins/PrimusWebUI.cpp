#include "PrimusWebUI.h"

#ifdef PRIMUS_BOARD

#include <display/core/Controller.h>
#include <display/core/ProfileManager.h>
#include <display/ui/default/PrimusSettingsUI.h>
#include <display/util/PsramAllocator.h>

#if !defined(GAGGIMATE_SIM)
#include <Update.h>
#include <display/drivers/PrimusDriver.h>
#include <esp_ota_ops.h>
#include <map>
#include <nvs.h>
#include <nvs_flash.h>
#include <vector>
#endif

namespace {
bool parseBoolArg(const String &value) { return value == "true" || value == "1"; }
} // namespace

namespace PrimusWebUI {

void registerRoutes(AsyncWebServer &server, Controller *controller) {
#if !defined(GAGGIMATE_SIM)
    server.on("/api/primus/pump-gain", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc(&psramAllocator);
        const uint8_t lv = controller->getClientController()->getPumpGainLevel();
        doc["pumpGainLevel"] = lv;
        doc["multiplier"] = controller->getClientController()->getPumpGainMultiplier();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/pump-gain", HTTP_POST, [controller](AsyncWebServerRequest *request) {
        if (!request->hasArg("level")) {
            request->send(400, "application/json", "{\"error\":\"Missing level (0, 1, or 2)\"}");
            return;
        }
        const int raw = request->arg("level").toInt();
        const uint8_t lv = static_cast<uint8_t>(constrain(raw, 0, 2));
        PrimusSettingsUI::setPumpGainLevel(controller, lv);
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc(&psramAllocator);
        doc["pumpGainLevel"] = lv;
        doc["multiplier"] = controller->getClientController()->getPumpGainMultiplier();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/paddle", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["enabled"] = client->isPaddleEnabled();
        doc["adc"] = client->getLastRawPaddleAdc();
        doc["min"] = client->getMinPaddleAdc();
        doc["max"] = client->getMaxPaddleAdc();
        doc["ratio"] = client->getPaddleRatio();
        doc["idle"] = client->isPaddleIdleSeen();
        doc["active"] = client->isPaddleBrewActive();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/paddle", HTTP_POST, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        if (request->hasParam("enabled")) {
            client->setPaddleEnabled(request->getParam("enabled")->value() == "1", true);
        }
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["enabled"] = client->isPaddleEnabled();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/thermal-pid", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        const auto &cur = client->getThermalPidTuning();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["bkp"] = cur.boilerKp;
        doc["bki"] = cur.boilerKi;
        doc["bkd"] = cur.boilerKd;
        doc["bff"] = cur.boilerFf;
        doc["gkp"] = cur.groupKp;
        doc["gki"] = cur.groupKi;
        doc["gkd"] = cur.groupKd;
        doc["gff"] = cur.groupFf;
        doc["ms"] = cur.sampleMs;
        serializeJson(doc, *response);
    });
    server.on("/api/primus/thermal-pid", HTTP_POST, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        PrimusControllerClient::ThermalPidTuning t = client->getThermalPidTuning();
        if (request->hasParam("reset")) {
            t = PrimusControllerClient::ThermalPidTuning{};
        } else {
            if (request->hasParam("bkp")) t.boilerKp = request->getParam("bkp")->value().toFloat();
            if (request->hasParam("bki")) t.boilerKi = request->getParam("bki")->value().toFloat();
            if (request->hasParam("bkd")) t.boilerKd = request->getParam("bkd")->value().toFloat();
            if (request->hasParam("bff")) t.boilerFf = request->getParam("bff")->value().toFloat();
            if (request->hasParam("gkp")) t.groupKp = request->getParam("gkp")->value().toFloat();
            if (request->hasParam("gki")) t.groupKi = request->getParam("gki")->value().toFloat();
            if (request->hasParam("gkd")) t.groupKd = request->getParam("gkd")->value().toFloat();
            if (request->hasParam("gff")) t.groupFf = request->getParam("gff")->value().toFloat();
            if (request->hasParam("ms")) t.sampleMs = static_cast<uint16_t>(request->getParam("ms")->value().toInt());
        }
        client->setThermalPidTuning(t, true);
        const auto &cur = client->getThermalPidTuning();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["bkp"] = cur.boilerKp;
        doc["bki"] = cur.boilerKi;
        doc["bkd"] = cur.boilerKd;
        doc["bff"] = cur.boilerFf;
        doc["gkp"] = cur.groupKp;
        doc["gki"] = cur.groupKi;
        doc["gkd"] = cur.groupKd;
        doc["gff"] = cur.groupFf;
        doc["ms"] = cur.sampleMs;
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/diag", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        const auto &tx = client->getLastTxPacket();
        const auto rx = client->getRxRaw19_22();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["model"] = client->getModelName();
        doc["steamOnMs"] = client->getSteamPulseOnMs();
        doc["boilerBypass"] = client->hasBoilerWordMagicBypass();
        doc["boilerFilled"] = client->isBoilerFilled();
        doc["boilerFilling"] = client->isBoilerFilling();
        doc["wlAdc"] = client->getWaterLevelAdc();
        doc["tankEmpty"] = client->isTankEmpty();
        doc["fault"] = static_cast<uint8_t>(client->getActiveFault());
        doc["faultMask"] = client->getFaultMask();
        char rxBuf[5] = {static_cast<char>(rx[0]), static_cast<char>(rx[1]), static_cast<char>(rx[2]),
                         static_cast<char>(rx[3]), '\0'};
        char tx20Buf[3] = {static_cast<char>(tx[20] ? tx[20] : '0'), static_cast<char>(tx[21] ? tx[21] : '0'), '\0'};
        doc["rx19_22"] = rxBuf;
        doc["tx20_21"] = tx20Buf;
        doc["padAdc"] = client->getLastRawPaddleAdc();
        doc["padMin"] = client->getMinPaddleAdc();
        doc["padMax"] = client->getMaxPaddleAdc();
        doc["presAdc"] = client->getLastRawPressureAdc();
        doc["presMinAdc"] = client->getMinPressureAdc();
        doc["presRawBar"] = client->getUnclippedPressureBar();
        doc["pumpDuty"] = client->getLastPumpDuty();
        doc["shotSamples"] = static_cast<uint32_t>(client->getLastShotSampleCount());
        doc["active"] = controller->isActive();
        doc["profile"] = controller->getProfileManager() ? controller->getProfileManager()->getSelectedProfile().label : String("");
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/last-shot.csv", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        static PrimusControllerClient::PrimusShotSample buf[PrimusControllerClient::MAX_SHOT_SAMPLES];
        const size_t n = client->copyLastShotSamples(buf, PrimusControllerClient::MAX_SHOT_SAMPLES);
        const String prof = controller->getProfileManager() ? controller->getProfileManager()->getSelectedProfile().label : String("");
        AsyncResponseStream *response = request->beginResponseStream("text/csv; charset=utf-8");
        response->addHeader("Content-Disposition", "attachment; filename=\"primus-last-shot.csv\"");
        response->printf("# model=%s,profile=%s,samples=%u\n", client->getModelName(), prof.c_str(), static_cast<unsigned>(n));
        response->print("t_ms,pressure_bar,flow_mls,target_pressure,target_flow,pump_duty_pct,boiler_c\n");
        for (size_t i = 0; i < n; ++i) {
            const auto &s = buf[i];
            response->printf("%lu,%.2f,%.2f,%.2f,%.2f,%u,%u\n",
                             static_cast<unsigned long>(s.tMs),
                             s.pressureCenti / 100.0f,
                             s.flowCenti / 100.0f,
                             s.targetPressureCenti / 100.0f,
                             s.targetFlowCenti / 100.0f,
                             static_cast<unsigned>(s.pumpDuty),
                             static_cast<unsigned>(s.boilerTempC));
        }
        request->send(response);
    });
    server.on("/api/primus/flow-ff", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        const auto cfg = client->getFlowFeedforward();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["a0"] = cfg.a0;
        doc["a1"] = cfg.a1;
        doc["a2"] = cfg.a2;
        doc["a3"] = cfg.a3;
        doc["enabled"] = cfg.isEnabled();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/api/primus/flow-ff", HTTP_POST, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        auto cfg = client->getFlowFeedforward();
        if (request->hasArg("a0")) cfg.a0 = request->arg("a0").toFloat();
        if (request->hasArg("a1")) cfg.a1 = request->arg("a1").toFloat();
        if (request->hasArg("a2")) cfg.a2 = request->arg("a2").toFloat();
        if (request->hasArg("a3")) cfg.a3 = request->arg("a3").toFloat();
        client->setFlowFeedforward(cfg, true);
        const auto cur = client->getFlowFeedforward();
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["ok"] = true;
        doc["a0"] = cur.a0;
        doc["a1"] = cur.a1;
        doc["a2"] = cur.a2;
        doc["a3"] = cur.a3;
        doc["enabled"] = cur.isEnabled();
        serializeJson(doc, *response);
        request->send(response);
    });
    server.on("/primus", HTTP_GET, [controller](AsyncWebServerRequest *request) {
        auto *client = controller->getClientController();
        String html =
            "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
            "<title>Primus Diagnostics</title><style>body{font-family:sans-serif;background:#111;color:#eee;max-width:460px;"
            "margin:32px auto;padding:0 16px}.box{background:#1c1c1c;border:1px solid #333;border-radius:12px;"
            "padding:16px;margin:14px 0}.kv{display:flex;justify-content:space-between;padding:6px 0;border-bottom:1px solid #2a2a2a;font-size:14px}"
            ".kv:last-child{border:0}.k{color:#999}.v{font-family:monospace;color:#9ee0e0}"
            "a.btn{display:block;text-align:center;padding:12px;margin-top:10px;border-radius:10px;text-decoration:none;font-weight:600;color:#fff;background:#2e9e5b}"
            "a.btn.sec{background:#2a2a2a;border:1px solid #444;color:#ddd}</style>"
            "<h2>Primus Diagnostics (";
        html += client->getModelName();
        html += ")</h2><p style='color:#999;font-size:13px'>All settings (paddle, reaction time, pump & thermal PID) live in Machine Settings. This page shows live hardware diagnostics.</p>"
                "<div class=box id=diag>Loading...</div>"
                "<a class=btn href=/api/primus/last-shot.csv>Download Last Shot Pump Duty (CSV)</a>"
                "<div class=box><div style='font-weight:600;margin-bottom:8px'>Flow Feedforward: u_ff = a0 + a1·Q + a2·P + a3·Q·P</div>"
                "<div style='color:#999;font-size:12px;margin-bottom:10px'>All zeros = disabled (falls back to pure PID). Saved to LittleFS immediately.</div>"
                "<div style='display:grid;grid-template-columns:1fr 1fr;gap:8px'>"
                "<label style='font-size:12px;color:#aaa'>a0 (Base %)<input id=ff_a0 type=number step=0.01 style='width:100%;box-sizing:border-box;margin-top:4px;padding:6px;background:#111;color:#fff;border:1px solid #444;border-radius:6px'></label>"
                "<label style='font-size:12px;color:#aaa'>a1 (Flow Q)<input id=ff_a1 type=number step=0.01 style='width:100%;box-sizing:border-box;margin-top:4px;padding:6px;background:#111;color:#fff;border:1px solid #444;border-radius:6px'></label>"
                "<label style='font-size:12px;color:#aaa'>a2 (Pressure P)<input id=ff_a2 type=number step=0.01 style='width:100%;box-sizing:border-box;margin-top:4px;padding:6px;background:#111;color:#fff;border:1px solid #444;border-radius:6px'></label>"
                "<label style='font-size:12px;color:#aaa'>a3 (Cross Q·P)<input id=ff_a3 type=number step=0.001 style='width:100%;box-sizing:border-box;margin-top:4px;padding:6px;background:#111;color:#fff;border:1px solid #444;border-radius:6px'></label>"
                "</div><div style='display:flex;gap:8px;margin-top:10px'>"
                "<button onclick=saveFf() style='flex:1;padding:9px;border:0;border-radius:8px;background:#2e9e5b;color:#fff;font-weight:600;cursor:pointer'>Save Feedforward</button>"
                "<button onclick=clearFf() style='padding:9px 12px;border:1px solid #444;border-radius:8px;background:#2a2a2a;color:#ddd;font-size:12px;cursor:pointer'>Reset to 0</button>"
                "</div><div id=ffSt style='font-size:12px;color:#9ee0e0;margin-top:6px'></div></div>";
        html += "<div class=box><b>NVS Read-Only Status (Factory 20KB Partition)</b>";
        {
            nvs_stats_t st{};
            if (nvs_get_stats(nullptr, &st) == ESP_OK) {
                html += "<div style='font-size:13px;color:#ccc;margin:6px 0'>Used: <b>" + String(st.used_entries) +
                        "</b> | Free: <b>" + String(st.free_entries) + "</b> | Total: <b>" + String(st.total_entries) +
                        "</b> | Namespaces: <b>" + String(st.namespace_count) + "</b></div>";
            }
            struct NvsKvItem {
                String key;
                String val;
            };
            std::map<String, std::vector<NvsKvItem>> nsKeys;
            nvs_iterator_t it = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY);
            while (it != nullptr) {
                nvs_entry_info_t info{};
                nvs_entry_info(it, &info);
                String valStr = "?";
                nvs_handle_t h;
                if (nvs_open(info.namespace_name, NVS_READONLY, &h) == ESP_OK) {
                    switch (info.type) {
                    case NVS_TYPE_U8: { uint8_t v = 0; if (nvs_get_u8(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_I8: { int8_t v = 0; if (nvs_get_i8(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_U16: { uint16_t v = 0; if (nvs_get_u16(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_I16: { int16_t v = 0; if (nvs_get_i16(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_U32: { uint32_t v = 0; if (nvs_get_u32(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_I32: { int32_t v = 0; if (nvs_get_i32(h, info.key, &v) == ESP_OK) valStr = String(v); break; }
                    case NVS_TYPE_STR: {
                        size_t len = 0;
                        if (nvs_get_str(h, info.key, nullptr, &len) == ESP_OK && len > 0 && len <= 128) {
                            std::vector<char> buf(len, '\0');
                            if (nvs_get_str(h, info.key, buf.data(), &len) == ESP_OK) valStr = "\"" + String(buf.data()) + "\"";
                        } else if (len > 128) { valStr = "[str " + String(len) + "B]"; }
                        break;
                    }
                    case NVS_TYPE_BLOB: {
                        size_t len = 0;
                        if (nvs_get_blob(h, info.key, nullptr, &len) == ESP_OK) {
                            valStr = "[blob " + String(len) + "B";
                            if (len == 4) {
                                float fv = 0.0f;
                                if (nvs_get_blob(h, info.key, &fv, &len) == ESP_OK) {
                                    char fb[24]; snprintf(fb, sizeof(fb), " f=%.4f", fv); valStr += fb;
                                }
                            }
                            valStr += "]";
                        }
                        break;
                    }
                    default: valStr = "[type " + String(static_cast<int>(info.type)) + "]"; break;
                    }
                    nvs_close(h);
                }
                nsKeys[String(info.namespace_name)].push_back({String(info.key), valStr});
                it = nvs_entry_next(it);
            }
            if (!nsKeys.empty()) {
                html += "<div style='font-size:12px;max-height:260px;overflow:auto;background:#141414;padding:8px;border-radius:8px'>";
                for (const auto &kv : nsKeys) {
                    html += "<div style='margin-bottom:8px'><b>" + kv.first + "</b> (" + String(kv.second.size()) + "):<br>";
                    for (const auto &item : kv.second) {
                        html += "<span style='display:inline-block;margin:2px 6px 2px 0'><code>" + item.key + "</code>=" + item.val + "</span>";
                    }
                    html += "</div>";
                }
                html += "</div>";
            }
        }
        html += "</div>";
        html += "<a class='btn sec' href=/settings/machine>Open Machine Settings (/settings/machine)</a>"
                "<a class='btn sec' href=/update>Firmware Update & OTA Slots (/update)</a>"
                "<a class='btn sec' href=/>Back to GaggiMate WebUI</a>"
                "<script>async function poll(){try{const d=await(await fetch('/api/primus/diag')).json();"
                "const row=(k,v)=>`<div class=kv><span class=k>${k}</span><span class=v>${v}</span></div>`;"
                "document.getElementById('diag').innerHTML="
                "row('Model / Steam Pulse',d.model+' / '+d.steamOnMs+' ms')+"
                "row('Active Profile',(d.profile||'-')+(d.active?' (Running)':''))+"
                "row('Live Pump Duty',d.pumpDuty+'% ('+d.shotSamples+' pts)')+"
                "row('Boiler Fill',d.boilerBypass?'Factory Magic Bypass (17801)':(d.boilerFilling?'Filling':(d.boilerFilled?'Full':'Pending')))+"
                "row('Boiler Level ADC',d.wlAdc+(d.wlAdc>=2500?' (Full)':' (Low)'))+"
                "row('Water Tank',d.tankEmpty?'Empty':'OK')+"
                "row('RX[19..22]',d.rx19_22)+"
                "row('TX[20..21]',d.tx20_21)+"
                "row('Pressure ADC',d.presAdc+' (min '+d.presMinAdc+', raw '+Number(d.presRawBar).toFixed(2)+' bar)')+"
                "row('Paddle ADC',d.padAdc+' ('+d.padMin+'..'+d.padMax+')')+"
                "row('Fault / Mask',d.fault+' / 0x'+d.faultMask.toString(16).toUpperCase().padStart(4,'0'));"
                "}catch(e){}}poll();setInterval(poll,500);"
                "async function loadFf(){try{const d=await(await fetch('/api/primus/flow-ff')).json();"
                "ff_a0.value=d.a0;ff_a1.value=d.a1;ff_a2.value=d.a2;ff_a3.value=d.a3;"
                "ffSt.textContent=d.enabled?'Status: Feedforward active':'Status: Disabled (all 0 -> pure PID)';}catch(e){}}"
                "async function saveFf(){const p=new URLSearchParams({a0:ff_a0.value||0,a1:ff_a1.value||0,a2:ff_a2.value||0,a3:ff_a3.value||0});"
                "const d=await(await fetch('/api/primus/flow-ff?'+p,{method:'POST'})).json();"
                "ffSt.textContent=d.enabled?'Saved & active':'Reset to 0 (pure PID)';}"
                "function clearFf(){ff_a0.value=0;ff_a1.value=0;ff_a2.value=0;ff_a3.value=0;saveFf();}"
                "loadFf();</script>";
        request->send(200, "text/html; charset=utf-8", html);
    });

    auto isStockPrimusPartition = [](const esp_partition_t *part, esp_app_desc_t *outDesc = nullptr) -> bool {
        if (!part) {
            return false;
        }
        esp_app_desc_t desc{};
        if (esp_ota_get_partition_description(part, &desc) != ESP_OK) {
            return false;
        }
        if (outDesc) {
            *outDesc = desc;
        }
        // Stock WPM KD360S/KD360X firmware is built on ESP-IDF v4.4.6; GaggiMate Primus is v4.4.7+
        return (strstr(desc.idf_ver, "v4.4.6") != nullptr || strstr(desc.version, "v4.4.6") != nullptr);
    };

    server.on("/update", HTTP_GET, [isStockPrimusPartition](AsyncWebServerRequest *request) {
        const esp_partition_t *running = esp_ota_get_running_partition();
        const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
        esp_app_desc_t runDesc{};
        esp_app_desc_t otherDesc{};
        const bool runOk = (running && esp_ota_get_partition_description(running, &runDesc) == ESP_OK);
        const bool otherOk = (other && esp_ota_get_partition_description(other, &otherDesc) == ESP_OK);
        const bool otherIsStock = isStockPrimusPartition(other);

        char runAddr[16] = "0x0";
        char otherAddr[16] = "0x0";
        if (running) {
            snprintf(runAddr, sizeof(runAddr), "0x%06X", static_cast<unsigned>(running->address));
        }
        if (other) {
            snprintf(otherAddr, sizeof(otherAddr), "0x%06X", static_cast<unsigned>(other->address));
        }

        String html =
            "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
            "<title>Primus OTA Slot Manager</title><style>body{font-family:sans-serif;background:#111;color:#eee;max-width:520px;"
            "margin:28px auto;padding:0 16px;line-height:1.55}button{padding:10px 18px;border:0;border-radius:8px;color:#fff;"
            "cursor:pointer;font-size:14px}button:disabled{opacity:.45;cursor:not-allowed}.box{background:#1c1c1c;"
            "border:1px solid #333;border-radius:12px;padding:16px;margin:14px 0}.warn{background:#2d200a;border-color:#a66c11}"
            ".tag{display:inline-block;padding:2px 8px;border-radius:6px;font-size:12px;margin-left:6px}"
            ".gm{background:#1f5e3b}.stock{background:#7d4e00}code{background:#2a2a2a;padding:2px 6px;border-radius:4px}"
            "a{color:#6bc5ff}</style>"
            "<h2>Primus Firmware OTA (/update)</h2><div class=box>"
            "<div>Active Slot: <b>";
        html += running ? running->label : "unknown";
        html += "</b> (<code>";
        html += runAddr;
        html += "</code>)<span class='tag gm'>GaggiMate</span>";
        if (runOk) {
            html += "<div style='font-size:12px;color:#999'>IDF: ";
            html += runDesc.idf_ver;
            html += "</div>";
        }
        html += "</div><div style='margin-top:8px'>Inactive Target Slot: <b>";
        html += other ? other->label : "none";
        html += "</b> (<code>";
        html += otherAddr;
        html += "</code>)";
        if (otherIsStock) {
            html += "<span class='tag stock'>Stock Firmware Detected</span>";
        } else if (otherOk) {
            html += "<span class='tag gm'>Custom Firmware</span>";
        }
        if (otherOk) {
            html += "<div style='font-size:12px;color:#999'>IDF: ";
            html += otherDesc.idf_ver;
            html += "</div>";
        }
        html += "</div></div>";

        if (otherIsStock) {
            html += "<div class='box warn'><b>Stock Firmware Slot Protection Active</b><p style='margin:8px 0 6px;font-size:13px'>"
                    "ESP32-S3 cannot overwrite its active slot <b>";
            html += running ? running->label : "app1";
            html += "</b> in place; uploading here writes to <b>";
            html += other ? other->label : "app0";
            html += "</b> and would overwrite the stock firmware.</p>"
                    "<p style='margin:6px 0;font-size:13px'><b>Safe steps to update GaggiMate while keeping stock firmware:</b><br>"
                    "1. Click the red button below to boot into the stock firmware;<br>"
                    "2. Open the stock OTA update page (<code>/update</code>) on your machine;<br>"
                    "3. Upload the new GaggiMate <code>.bin</code> there — it writes back to <code>";
            html += running ? running->label : "app1";
            html += "</code>, leaving the stock slot intact.<br>"
                    "(USB-TTL flashing to offset <code>";
            html += runAddr;
            html += "</code> also preserves the stock slot.)</p></div>";
        }

        html += "<div class=box><form id=uf method=POST action='/update' enctype=multipart/form-data>"
                "<input id=fwFile type=file name=firmware accept=.bin required><br><br>";
        if (otherIsStock) {
            html += "<label style='display:block;font-size:13px;color:#f3b552;margin-bottom:12px'>"
                    "<input type=checkbox id=forceChk onchange=\"document.getElementById('upBtn').disabled=!this.checked;"
                    "document.getElementById('uf').action=this.checked?'/update?force=1':'/update'\"> "
                    "I have a backup and confirm overwriting the stock firmware slot</label>"
                    "<button id=upBtn type=submit disabled style=background:#2e9e5b>Force Upload & Overwrite Slot</button>";
        } else {
            html += "<button id=upBtn type=submit style=background:#2e9e5b>Upload .bin to Inactive Slot</button>";
        }
        html += "<div id=progWrap style='display:none;margin-top:12px'>"
                "<div style='background:#333;border-radius:6px;overflow:hidden;height:20px'>"
                "<div id=progBar style='width:0%;height:100%;background:#2e9e5b;transition:width .15s'></div></div>"
                "<div id=progTxt style='margin-top:6px;font-size:13px;color:#ccc'>Preparing upload...</div></div>"
                "</form></div>"
                "<script>(function(){"
                "var maxSz=" + String(other ? static_cast<unsigned long>(other->size) : 4718592UL) + ";"
                "var f=document.getElementById('uf'),fi=document.getElementById('fwFile'),"
                "btn=document.getElementById('upBtn'),pw=document.getElementById('progWrap'),"
                "pb=document.getElementById('progBar'),pt=document.getElementById('progTxt');"
                "f.addEventListener('submit',function(e){"
                "e.preventDefault();if(!fi.files.length)return;var file=fi.files[0];"
                "pw.style.display='block';"
                "if(file.size>maxSz){pb.style.width='100%';pb.style.background='#c0392b';"
                "pt.textContent='File too large: '+(file.size/1048576).toFixed(2)+' MB (slot limit '+(maxSz/1048576).toFixed(2)+' MB)';return;}"
                "btn.disabled=true;pb.style.width='0%';pb.style.background='#2e9e5b';pt.textContent='Uploading...';"
                "var xhr=new XMLHttpRequest(),t0=Date.now();"
                "xhr.upload.onprogress=function(ev){if(!ev.lengthComputable)return;"
                "var pct=Math.min(100,Math.round(ev.loaded*100/ev.total));"
                "var dt=Math.max(0.1,(Date.now()-t0)/1000),spd=(ev.loaded/1024/dt).toFixed(0);"
                "pb.style.width=pct+'%';"
                "pt.textContent=(pct<100?'Flashing: ':'Verifying & rebooting: ')+pct+'% ('+(ev.loaded/1048576).toFixed(2)+'/'+(ev.total/1048576).toFixed(2)+' MB, '+spd+' KB/s)';};"
                "xhr.onload=function(){"
                "if(xhr.status===200){pb.style.width='100%';pt.textContent=xhr.responseText||'Flash OK, rebooting...';}"
                "else{pb.style.background='#c0392b';pt.textContent='Failed ('+xhr.status+'): '+(xhr.responseText||'Unknown error');btn.disabled=false;}};"
                "xhr.onerror=function(){pb.style.background='#c0392b';pt.textContent='Connection lost (if 100%, device may have rebooted — refresh shortly)';btn.disabled=false;};"
                "var fd=new FormData();fd.append('firmware',file,file.name);"
                "xhr.open('POST',f.action,true);xhr.send(fd);"
                "});})();</script>"
                "<div class=box><p style='margin:0 0 10px'>Switch boot slot (";
        html += other ? other->label : "other";
        html += otherIsStock ? ": Stock Firmware" : "";
        html += ") & reboot:</p><form method=POST action=/update/switch-slot>"
                "<button type=submit style=background:#c0392b>";
        html += otherIsStock ? "Switch Back to Stock Firmware & Reboot" : "Switch to Inactive Slot & Reboot";
        html += "</button></form></div>"
                "<p><a href=/primus>Primus Diagnostics (/primus)</a></p>";
        request->send(200, "text/html; charset=utf-8", html);
    });

    // IMPORTANT: Register sub-routes (/update/switch-slot) BEFORE /update!
    // ESPAsyncWebServer's default BackwardCompatible matcher makes "/update" match "/update/*" too!
    server.on("/update/switch-slot", HTTP_POST, [](AsyncWebServerRequest *request) {
        const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
        if (next != nullptr && esp_ota_set_boot_partition(next) == ESP_OK) {
            AsyncWebServerResponse *resp =
                request->beginResponse(200, "text/plain; charset=utf-8", String("Switched boot slot to ") + next->label + ", rebooting...");
            resp->addHeader("Connection", "close");
            request->send(resp);
            delay(400);
            ESP.restart();
        } else {
            request->send(500, "text/plain; charset=utf-8", "Failed to switch OTA slot");
        }
    });

    static bool s_primusOtaBlocked = false;
    static bool s_primusOtaStarted = false;
    server.on(
        "/update", HTTP_POST,
        [](AsyncWebServerRequest *request) {
            if (s_primusOtaBlocked) {
                s_primusOtaBlocked = false;
                s_primusOtaStarted = false;
                request->send(403, "text/plain; charset=utf-8",
                              "Blocked: stock firmware detected in inactive slot. Switch to stock slot first, or check Force Overwrite.");
                return;
            }
            const bool ok = s_primusOtaStarted && !Update.hasError();
            s_primusOtaStarted = false;
            if (!ok) {
                PrimusDriver::getInstance()->setBrightness(16);
            }
            AsyncWebServerResponse *resp = request->beginResponse(
                ok ? 200 : 500, "text/plain; charset=utf-8",
                ok ? "Flash succeeded, rebooting..." : String("Flash failed: ") + Update.errorString());
            resp->addHeader("Connection", "close");
            request->send(resp);
            if (ok) {
                delay(400);
                ESP.restart();
            }
        },
        [isStockPrimusPartition](AsyncWebServerRequest *request, const String &, size_t index, uint8_t *data, size_t len, bool final) {
            if (index == 0) {
                s_primusOtaBlocked = false;
                s_primusOtaStarted = false;
                const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
                const bool force = request->hasParam("force") && request->getParam("force")->value() == "1";
                if (isStockPrimusPartition(other) && !force) {
                    s_primusOtaBlocked = true;
                    return;
                }
                // Turn off LCD backlight during flash write to prevent RGB DMA bus-contention flicker
                PrimusDriver::getInstance()->setBrightness(0);
                s_primusOtaStarted = Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH);
            }
            if (s_primusOtaBlocked || !s_primusOtaStarted) {
                return;
            }
            if (!Update.hasError() && len > 0) {
                Update.write(data, len);
            }
            if (final && !Update.hasError()) {
                Update.end(true);
            }
        });
#endif
}

void handleSettingsPost(AsyncWebServerRequest *request, Controller *controller, bool profileChanged) {
    if (request->hasArg("primusModel")) {
        PrimusSettingsUI::setPrimusModel(
            controller, static_cast<uint8_t>(constrain(request->arg("primusModel").toInt(), 0, 1)));
    } else if (profileChanged && request->hasArg("machineProfileSelection")) {
        const String sel = request->arg("machineProfileSelection");
        if (sel.indexOf("wpm-primus-kd360s") >= 0) {
            PrimusSettingsUI::setPrimusModel(controller, 1);
        } else if (sel.indexOf("wpm-primus") >= 0) {
            PrimusSettingsUI::setPrimusModel(controller, 0);
        }
    }
    if (request->hasArg("primusPidOverride")) {
        PrimusSettingsUI::setPidOverride(controller, parseBoolArg(request->arg("primusPidOverride")));
    }
    if (request->hasArg("primusPressKp") || request->hasArg("primusPressKi") || request->hasArg("primusPressKd") ||
        request->hasArg("primusPressHighKi") || request->hasArg("primusFlowKp") || request->hasArg("primusFlowKi") ||
        request->hasArg("primusFlowKd") || request->hasArg("primusFlowMaxDuty") ||
        request->hasArg("primusPressSampleMs") || request->hasArg("primusFlowSampleMs") ||
        request->hasArg("primusTxIntervalMs")) {
        PrimusSettingsUI::setPidTunings(
            controller,
            request->hasArg("primusPressKp") ? request->arg("primusPressKp").toFloat() : PrimusSettingsUI::getPressKp(),
            request->hasArg("primusPressKi") ? request->arg("primusPressKi").toFloat() : PrimusSettingsUI::getPressKi(),
            request->hasArg("primusPressKd") ? request->arg("primusPressKd").toFloat() : PrimusSettingsUI::getPressKd(),
            request->hasArg("primusPressHighKi") ? request->arg("primusPressHighKi").toFloat()
                                                 : PrimusSettingsUI::getPressHighKi(),
            request->hasArg("primusFlowKp") ? request->arg("primusFlowKp").toFloat() : PrimusSettingsUI::getFlowKp(),
            request->hasArg("primusFlowKi") ? request->arg("primusFlowKi").toFloat() : PrimusSettingsUI::getFlowKi(),
            request->hasArg("primusFlowKd") ? request->arg("primusFlowKd").toFloat() : PrimusSettingsUI::getFlowKd(),
            request->hasArg("primusFlowMaxDuty") ? request->arg("primusFlowMaxDuty").toFloat()
                                                 : PrimusSettingsUI::getFlowMaxDuty(),
            request->hasArg("primusPressSampleMs")
                ? static_cast<uint16_t>(request->arg("primusPressSampleMs").toInt())
                : PrimusSettingsUI::getPressSampleMs(),
            request->hasArg("primusFlowSampleMs")
                ? static_cast<uint16_t>(request->arg("primusFlowSampleMs").toInt())
                : PrimusSettingsUI::getFlowSampleMs(),
            request->hasArg("primusTxIntervalMs")
                ? static_cast<uint16_t>(request->arg("primusTxIntervalMs").toInt())
                : PrimusSettingsUI::getTxIntervalMs());
    }
    if (request->hasArg("primusSteamLevel")) {
        PrimusSettingsUI::setSteamLevel(
            controller, static_cast<uint8_t>(constrain(request->arg("primusSteamLevel").toInt(), 1, 7)));
    }
    if (request->hasArg("pumpGainLevel")) {
        PrimusSettingsUI::setPumpGainLevel(
            controller, static_cast<uint8_t>(constrain(request->arg("pumpGainLevel").toInt(), 0, 2)));
    }
    if (request->hasArg("primusMaxBrewSec")) {
        PrimusSettingsUI::setMaxBrewSec(
            controller, static_cast<uint16_t>(constrain(request->arg("primusMaxBrewSec").toInt(), 0, 3600)));
    }
    if (request->hasArg("primusFlowLimit")) {
        PrimusSettingsUI::setFlowLimit(controller, parseBoolArg(request->arg("primusFlowLimit")));
    }
    if (request->hasArg("primusSleepMin")) {
        PrimusSettingsUI::setSleepMin(
            controller, static_cast<uint16_t>(constrain(request->arg("primusSleepMin").toInt(), 0, 240)));
    }
    if (request->hasArg("primusCleanShots")) {
        PrimusSettingsUI::setCleanShots(
            controller, static_cast<uint16_t>(constrain(request->arg("primusCleanShots").toInt(), 0, 1000)));
    }
}

void appendSettingsJson(JsonDocument &doc) {
    doc["primusModel"] = PrimusSettingsUI::getPrimusModel();
    doc["primusPidOverride"] = PrimusSettingsUI::getPidOverride();
    doc["primusPressKp"] = PrimusSettingsUI::getPressKp();
    doc["primusPressKi"] = PrimusSettingsUI::getPressKi();
    doc["primusPressKd"] = PrimusSettingsUI::getPressKd();
    doc["primusPressHighKi"] = PrimusSettingsUI::getPressHighKi();
    doc["primusFlowKp"] = PrimusSettingsUI::getFlowKp();
    doc["primusFlowKi"] = PrimusSettingsUI::getFlowKi();
    doc["primusFlowKd"] = PrimusSettingsUI::getFlowKd();
    doc["primusFlowMaxDuty"] = PrimusSettingsUI::getFlowMaxDuty();
    doc["primusPressSampleMs"] = PrimusSettingsUI::getPressSampleMs();
    doc["primusFlowSampleMs"] = PrimusSettingsUI::getFlowSampleMs();
    doc["primusTxIntervalMs"] = PrimusSettingsUI::getTxIntervalMs();
    doc["primusSteamLevel"] = PrimusSettingsUI::getSteamLevel();
    doc["pumpGainLevel"] = PrimusSettingsUI::getPumpGainLevel();
    doc["primusMaxBrewSec"] = PrimusSettingsUI::getMaxBrewSec();
    doc["primusFlowLimit"] = PrimusSettingsUI::getFlowLimit();
    doc["primusSleepMin"] = PrimusSettingsUI::getSleepMin();
    doc["primusCleanShots"] = PrimusSettingsUI::getCleanShots();
}

} // namespace PrimusWebUI

#endif // PRIMUS_BOARD
