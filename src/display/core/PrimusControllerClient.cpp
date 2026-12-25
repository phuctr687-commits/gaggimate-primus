#include "PrimusControllerClient.h"
#ifndef GAGGIMATE_SIM
#include "Protocol.h"
#endif
#if !defined(GAGGIMATE_SIM) && !defined(QEMU_BUILD)
#include <NimBLEDevice.h>
#endif
#include "Settings.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#ifndef GAGGIMATE_SIM
#include <nvs.h>
#endif
#include <algorithm>
#include <cmath>

void PrimusControllerClient::enableUart(uint8_t rxPin, uint8_t txPin, HardwareSerial &port, uint32_t baud) {
    _uartRxPin = rxPin;
    _uartTxPin = txPin;
#ifdef GAGGIMATE_SIM
    (void)port;
    _uartPort = nullptr;
    _uartBaud = baud;
#else
    _uartPort = &port;
    _uartBaud = (baud == gm_uart::DEFAULT_BAUD) ? 19200 : baud;
#endif
}

void PrimusControllerClient::loadFactoryCalibration() {
    uint16_t minP = _minPressureAdc;
    float slope = _pressureSlope;
    float intercept = _presIntercept;
    uint16_t minPad = _minPaddleAdc;
    uint16_t maxPad = _maxPaddleAdc;

#ifndef GAGGIMATE_SIM
    // Stock KD360S/KD360X stores MinPaddle/MaxPaddle/MinPressureADC as i32 or u16 depending on firmware version.
    // Use raw nvs_get_* across all integer widths so factory paddle calibration (e.g. 1933..3410) is always loaded!
    nvs_handle_t h;
    if (nvs_open("Calibration", NVS_READONLY, &h) == ESP_OK) {
        auto readInt = [h](const char *key, uint16_t fallback) -> uint16_t {
            int32_t i32 = 0;
            uint32_t u32 = 0;
            uint16_t u16 = 0;
            int16_t i16 = 0;
            if (nvs_get_i32(h, key, &i32) == ESP_OK && i32 >= 0 && i32 <= 65535) return static_cast<uint16_t>(i32);
            if (nvs_get_u32(h, key, &u32) == ESP_OK && u32 <= 65535) return static_cast<uint16_t>(u32);
            if (nvs_get_u16(h, key, &u16) == ESP_OK) return u16;
            if (nvs_get_i16(h, key, &i16) == ESP_OK && i16 >= 0) return static_cast<uint16_t>(i16);
            return fallback;
        };
        auto readFloat = [h](const char *key, float fallback) -> float {
            size_t len = sizeof(float);
            float v = fallback;
            if (nvs_get_blob(h, key, &v, &len) == ESP_OK && len == sizeof(float)) return v;
            return fallback;
        };
        minP = readInt("MinPressureADC", minP);
        slope = readFloat("PressureSlope", slope);
        intercept = readFloat("PresIntercept", intercept);
        minPad = readInt("MinPaddle", minPad);
        maxPad = readInt("MaxPaddle", maxPad);
        nvs_close(h);
    }
#else
    Preferences prefs;
    if (prefs.begin("Calibration", true)) {
        minP = prefs.getUShort("MinPressureADC", _minPressureAdc);
        slope = prefs.getFloat("PressureSlope", _pressureSlope);
        intercept = prefs.getFloat("PresIntercept", _presIntercept);
        minPad = prefs.getUShort("MinPaddle", _minPaddleAdc);
        maxPad = prefs.getUShort("MaxPaddle", _maxPaddleAdc);
        prefs.end();
    }
#endif

    if (minP >= 100 && minP <= 1500) {
        _minPressureAdc = minP;
    }
    if (std::isfinite(slope) && slope >= 0.001f && slope <= 0.05f) {
        _pressureSlope = slope;
    }
    if (std::isfinite(intercept) && intercept >= -15.0f && intercept <= 15.0f) {
        _presIntercept = intercept;
    }
    if (minPad >= 200 && maxPad <= 4095 && maxPad > minPad + 200) {
        _minPaddleAdc = minPad;
        _maxPaddleAdc = maxPad;
    }
    ESP_LOGI("PrimusClient", "Calibration: P(min=%u, slope=%.4f, off=%.4f) Paddle(%u..%u)",
             _minPressureAdc, _pressureSlope, _presIntercept, _minPaddleAdc, _maxPaddleAdc);
}

void PrimusControllerClient::loadFactoryModel() {
    _detectedModel = PrimusModel::KD360X;
    _steamPulseOnMs = 70;
    Preferences prefs;
    if (prefs.begin("MachineInfo", true)) {
        String modelName = prefs.getString("ModelName", "");
        String region = prefs.getString("GlobalRegion", "");
        prefs.end();
        modelName.toUpperCase();
        region.toUpperCase();
        if (modelName.indexOf("KD360S") >= 0) {
            _detectedModel = PrimusModel::KD360S;
        } else if (modelName.indexOf("KD360X") >= 0) {
            _detectedModel = PrimusModel::KD360X;
        }
        // Region steam pulse timing: KR (60Hz) uses 90ms ON; 3C/DE/RU (50Hz) use 70ms ON.
        _steamPulseOnMs = (region.indexOf("KR") >= 0) ? 90 : 70;
        ESP_LOGI("PrimusClient", "Factory NVS MachineInfo: Model='%s' Region='%s' -> detected=%s, steamOn=%ums",
                 modelName.c_str(), region.c_str(),
                 (_detectedModel == PrimusModel::KD360S) ? "KD360S" : "KD360X", _steamPulseOnMs);
    } else {
        ESP_LOGI("PrimusClient", "Factory NVS MachineInfo not found -> default KD360X, steamOn=70ms");
    }
    if (_modelPref == PrimusModelPref::Auto) {
        _primusModel = _detectedModel;
    }
}

void PrimusControllerClient::loadFactoryBoilerWord() {
    // Stock KD360S HandleFillBoiler:
    // Factory NVS "Settings"/"BoilerWord" == 17801 (0x4589) is the magic bypass flag indicating
    // the machine already completed initial boiler fill (or runs low-conductivity RO water).
    // Read-only: never modifies factory NVS.
    uint16_t boilerWord = 0;
#ifndef GAGGIMATE_SIM
    nvs_handle_t h;
    if (nvs_open("Settings", NVS_READONLY, &h) == ESP_OK) {
        uint16_t u16 = 0;
        int32_t i32 = 0;
        uint32_t u32 = 0;
        int16_t i16 = 0;
        if (nvs_get_u16(h, "BoilerWord", &u16) == ESP_OK) {
            boilerWord = u16;
        } else if (nvs_get_i32(h, "BoilerWord", &i32) == ESP_OK && i32 >= 0 && i32 <= 65535) {
            boilerWord = static_cast<uint16_t>(i32);
        } else if (nvs_get_u32(h, "BoilerWord", &u32) == ESP_OK && u32 <= 65535) {
            boilerWord = static_cast<uint16_t>(u32);
        } else if (nvs_get_i16(h, "BoilerWord", &i16) == ESP_OK && i16 >= 0) {
            boilerWord = static_cast<uint16_t>(i16);
        }
        nvs_close(h);
    }
#endif
    static constexpr uint16_t STOCK_BOILER_MAGIC_WORD = 0x4589u; // 17801
    if (boilerWord == STOCK_BOILER_MAGIC_WORD) {
        _boilerWordMagicBypass = true;
        _boilerFilled = true;
        _boilerFilling = false;
        _coldBootFillCheckDone = true;
        ESP_LOGI("PrimusClient", "Factory NVS Settings/BoilerWord=%u (0x4589 magic bypass) - skipping auto-fill",
                 boilerWord);
    } else {
        ESP_LOGI("PrimusClient", "Factory NVS Settings/BoilerWord=%u - 30s startup fill check armed", boilerWord);
    }
}

void PrimusControllerClient::initHeaterPids() {
    loadThermalPidTuning();
    loadPaddleSettings();
    // Stock KD360S & KD360X 3 thermal PIDs:
    // Defaults: Coffee boiler (10.0, 7.0, 5.0, 1000ms), Group head (3.2, 1.2, 0.0, 1000ms)
    _boilerTempPid.reset();
    _boilerTempPid.setSampleTime(_thermalPid.sampleMs);
    _boilerTempPid.setOutputLimits(0.0f, 100.0f);
    _boilerTempPid.setTunings(_thermalPid.boilerKp, _thermalPid.boilerKi, _thermalPid.boilerKd);
    _boilerTempPid.setDeadband(0.0f);

    _groupTempPid.reset();
    _groupTempPid.setSampleTime(_thermalPid.sampleMs);
    _groupTempPid.setOutputLimits(0.0f, 100.0f);
    _groupTempPid.setTunings(_thermalPid.groupKp, _thermalPid.groupKi, _thermalPid.groupKd);
    _groupTempPid.setDeadband(0.0f);

    // PID #3 Steam heater temp: Kp=1.0, Ki=0.2, Kd=0.1, output 0.1..100%
    _steamTempPid.reset();
    _steamTempPid.setSampleTime(1000);
    _steamTempPid.setOutputLimits(0.1f, 100.0f);
    _steamTempPid.setTunings(1.0f, 0.2f, 0.1f);
    _steamTempPid.setDeadband(0.0f);
}

void PrimusControllerClient::setThermalPidTuning(const ThermalPidTuning &t, bool persist) {
    ThermalPidTuning clamped{};
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _thermalPid.boilerKp = std::clamp(t.boilerKp, 0.0f, 200.0f);
        _thermalPid.boilerKi = std::clamp(t.boilerKi, 0.0f, 100.0f);
        _thermalPid.boilerKd = std::clamp(t.boilerKd, 0.0f, 100.0f);
        _thermalPid.boilerFf = std::clamp(t.boilerFf, 0.0f, 100.0f);
        _thermalPid.groupKp = std::clamp(t.groupKp, 0.0f, 200.0f);
        _thermalPid.groupKi = std::clamp(t.groupKi, 0.0f, 100.0f);
        _thermalPid.groupKd = std::clamp(t.groupKd, 0.0f, 100.0f);
        _thermalPid.groupFf = std::clamp(t.groupFf, 0.0f, 100.0f);
        _thermalPid.sampleMs = std::clamp<uint16_t>(t.sampleMs, 200u, 2000u);

        _boilerTempPid.setSampleTime(_thermalPid.sampleMs);
        _boilerTempPid.setTunings(_thermalPid.boilerKp, _thermalPid.boilerKi, _thermalPid.boilerKd);
        _groupTempPid.setSampleTime(_thermalPid.sampleMs);
        _groupTempPid.setTunings(_thermalPid.groupKp, _thermalPid.groupKi, _thermalPid.groupKd);
        clamped = _thermalPid;
    }

#ifndef GAGGIMATE_SIM
    if (persist) {
        File f = LittleFS.open("/primus_thermal_pid.json", "w");
        if (f) {
            JsonDocument doc;
            doc["bkp"] = clamped.boilerKp;
            doc["bki"] = clamped.boilerKi;
            doc["bkd"] = clamped.boilerKd;
            doc["bff"] = clamped.boilerFf;
            doc["gkp"] = clamped.groupKp;
            doc["gki"] = clamped.groupKi;
            doc["gkd"] = clamped.groupKd;
            doc["gff"] = clamped.groupFf;
            doc["ms"] = clamped.sampleMs;
            serializeJson(doc, f);
            f.close();
        }
    }
#else
    (void)persist;
    (void)clamped;
#endif
}

void PrimusControllerClient::loadThermalPidTuning() {
#ifndef GAGGIMATE_SIM
    if (!LittleFS.exists("/primus_thermal_pid.json")) {
        return;
    }
    File f = LittleFS.open("/primus_thermal_pid.json", "r");
    if (!f) {
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, f) == DeserializationError::Ok) {
        ThermalPidTuning t = _thermalPid;
        t.boilerKp = doc["bkp"] | t.boilerKp;
        t.boilerKi = doc["bki"] | t.boilerKi;
        t.boilerKd = doc["bkd"] | t.boilerKd;
        t.boilerFf = doc["bff"] | t.boilerFf;
        t.groupKp = doc["gkp"] | t.groupKp;
        t.groupKi = doc["gki"] | t.groupKi;
        t.groupKd = doc["gkd"] | t.groupKd;
        t.groupFf = doc["gff"] | t.groupFf;
        t.sampleMs = doc["ms"] | t.sampleMs;
        setThermalPidTuning(t, false);
    }
    f.close();
#endif
}

void PrimusControllerClient::setFlowFeedforward(const FlowFeedforwardConfig &cfg, bool persist) {
    FlowFeedforwardConfig clamped{};
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _flowFf.a0 = std::clamp(cfg.a0, -50.0f, 50.0f);
        _flowFf.a1 = std::clamp(cfg.a1, -20.0f, 30.0f);
        _flowFf.a2 = std::clamp(cfg.a2, -20.0f, 30.0f);
        _flowFf.a3 = std::clamp(cfg.a3, -10.0f, 10.0f);
        clamped = _flowFf;
    }
#ifndef GAGGIMATE_SIM
    if (persist) {
        File f = LittleFS.open("/primus_flow_ff.json", "w");
        if (f) {
            JsonDocument doc;
            doc["a0"] = clamped.a0;
            doc["a1"] = clamped.a1;
            doc["a2"] = clamped.a2;
            doc["a3"] = clamped.a3;
            serializeJson(doc, f);
            f.close();
        }
    }
#else
    (void)persist;
    (void)clamped;
#endif
}

void PrimusControllerClient::loadFlowFeedforward() {
#ifndef GAGGIMATE_SIM
    if (!LittleFS.exists("/primus_flow_ff.json")) {
        return;
    }
    File f = LittleFS.open("/primus_flow_ff.json", "r");
    if (!f) {
        return;
    }
    JsonDocument doc;
    if (!deserializeJson(doc, f)) {
        FlowFeedforwardConfig cfg{};
        cfg.a0 = doc["a0"] | 0.0f;
        cfg.a1 = doc["a1"] | 0.0f;
        cfg.a2 = doc["a2"] | 0.0f;
        cfg.a3 = doc["a3"] | 0.0f;
        setFlowFeedforward(cfg, false);
    }
    f.close();
#endif
}

void PrimusControllerClient::setPaddleEnabled(bool enabled, bool persist) {
    bool fireRelease = false;
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _paddleEnabled = enabled;
        if (!enabled) {
            _paddleEngageStableCnt = 0;
            _paddleRatio = 0.0f;
            if (_paddleBrewActive) {
                _paddleBrewActive = false;
                fireRelease = true;
            }
        }
    }
    if (fireRelease && _buttonCb) {
        _buttonCb(0, false);
    }
#ifndef GAGGIMATE_SIM
    if (persist) {
        File f = LittleFS.open("/primus_paddle.json", "w");
        if (f) {
            JsonDocument doc;
            doc["en"] = enabled;
            serializeJson(doc, f);
            f.close();
        }
    }
#else
    (void)persist;
#endif
}

void PrimusControllerClient::loadPaddleSettings() {
#ifndef GAGGIMATE_SIM
    if (!LittleFS.exists("/primus_paddle.json")) {
        return;
    }
    File f = LittleFS.open("/primus_paddle.json", "r");
    if (!f) {
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, f) == DeserializationError::Ok) {
        _paddleEnabled = doc["en"] | false;
    }
    f.close();
#endif
}

#if !defined(GAGGIMATE_SIM)
void PrimusControllerClient::earlyKeepaliveTask(void *arg) {
    auto *self = static_cast<PrimusControllerClient *>(arg);
    uint8_t rxBuf[28]{};
    size_t rxPos = 0;
    uint8_t echo23 = 0;
    uint32_t lastTxMs = 0;

    auto sendSafeBootKeepalive = [&]() {
        uint8_t tx[37]{};
        tx[0] = 'v';
        tx[1] = 0x22;
        tx[2] = 1; // Stock KD360S boot/logo state (keeps power board awake; 0+6 cuts power!)
        tx[3] = 0; // Idle mode
        for (int i = 14; i <= 21; ++i) {
            tx[i] = '0'; // All heaters, pumps, and valves OFF during boot
        }
        tx[34] = echo23;
        uint8_t sum = 0;
        for (size_t i = 0; i < 35; ++i) {
            sum += tx[i];
        }
        tx[35] = sum;
        tx[36] = static_cast<uint8_t>(sum ^ 0xFF);
        if (self->_uartPort) {
            self->_uartPort->write(tx, sizeof(tx));
        }
        lastTxMs = millis();
    };

    sendSafeBootKeepalive();

    while (self->_earlyKeepaliveRunning) {
        bool gotValidRx = false;
        while (self->_uartPort && self->_uartPort->available() > 0) {
            const uint8_t b = static_cast<uint8_t>(self->_uartPort->read());
            if (rxPos == 0) {
                if (b == 'g') {
                    rxBuf[rxPos++] = b;
                }
            } else if (rxPos == 1) {
                if (b == 26) {
                    rxBuf[rxPos++] = b;
                } else {
                    rxPos = (b == 'g') ? 1 : 0;
                }
            } else {
                rxBuf[rxPos++] = b;
                if (rxPos == 28) {
                    uint8_t sum = 0;
                    for (size_t i = 0; i < 26; ++i) {
                        sum += rxBuf[i];
                    }
                    if (rxBuf[26] == sum && rxBuf[27] == static_cast<uint8_t>(sum ^ 0xFF)) {
                        echo23 = rxBuf[23];
                        self->_pbEcho23 = echo23;
                        gotValidRx = true;
                    }
                    rxPos = 0;
                }
            }
        }
        if (gotValidRx || (millis() - lastTxMs) >= 150) {
            sendSafeBootKeepalive();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    self->_earlyKeepaliveExited = true;
    vTaskDelete(nullptr);
}

void PrimusControllerClient::startEarlyKeepalive(uint8_t rxPin, uint8_t txPin) {
    if (_earlyKeepaliveRunning || _initialized) {
        return;
    }
    pinMode(42, INPUT_PULLUP);
    pinMode(20, OUTPUT);
    _uartRxPin = rxPin;
    _uartTxPin = txPin;
    _uartPort = &Serial1;
    _uartBaud = 19200;
    if (!_uartStarted) {
        _uartPort->begin(_uartBaud, SERIAL_8N1, _uartRxPin, _uartTxPin);
        _uartStarted = true;
    }
    _earlyKeepaliveRunning = true;
    _earlyKeepaliveExited = false;
    xTaskCreatePinnedToCore(earlyKeepaliveTask, "PrimusKeepalive", 3072, this, 2, nullptr, 0);
    // Detect factory MachineInfo/ModelName early so UI init sees KD360S/KD360X before comms.init() runs
    loadFactoryModel();
}

void PrimusControllerClient::stopEarlyKeepalive() {
    if (!_earlyKeepaliveRunning) {
        return;
    }
    _earlyKeepaliveRunning = false;
    const uint32_t start = millis();
    while (!_earlyKeepaliveExited && (millis() - start) < 200) {
        delay(5);
    }
}
#endif

void PrimusControllerClient::init(const String &) {
    if (_initialized) {
        return;
    }
    _initialized = true;
    _bootAt = millis();
    loadFactoryModel();
    initHeaterPids();
    updateStockPidGains();
    loadFactoryCalibration();
    loadFactoryBoilerWord();
    loadFlowFeedforward();
#ifndef GAGGIMATE_SIM
    if (_uartPort && !_uartStarted) {
        _uartPort->begin(_uartBaud, SERIAL_8N1, _uartRxPin, _uartTxPin);
        _uartStarted = true;
    }
#endif
#ifndef GAGGIMATE_SIM
    pinMode(PIN_PADDLE_ADC, ANALOG);
    pinMode(PIN_PRESSURE_ADC, ANALOG);
#endif
#if !defined(GAGGIMATE_SIM) && !defined(QEMU_BUILD)
    if (!NimBLEDevice::getInitialized()) {
        NimBLEDevice::init("GaggiMate");
        NimBLEDevice::setPower(ESP_PWR_LVL_P9);
        ESP_LOGI("PrimusClient", "NimBLE initialized for BLE scale scanning");
    }
#endif
    ESP_LOGI("PrimusClient", "Serial1 started at %lu baud (RX=%u, TX=%u)",
             static_cast<unsigned long>(_uartBaud), _uartRxPin, _uartTxPin);
#if !defined(GAGGIMATE_SIM)
    // Hand off from early boot keepalive right before launching PrimusControl (<5ms gap).
    stopEarlyKeepalive();
    // Run the 100ms power-board UART + PID + safety loop in its own high-priority FreeRTOS task
    // on Core 1 (prio 4) so blocking BLE scale reconnects or LVGL draws in loop() can never stall control.
    if (!_controlTaskRunning) {
        _controlTaskRunning = true;
        BaseType_t ok = xTaskCreatePinnedToCore(controlTask, "PrimusControl", 6144, this, 4, &_controlTaskHandle, 1);
        if (ok != pdPASS) {
            _controlTaskRunning = false;
            _controlTaskHandle = nullptr;
            ESP_LOGE("PrimusClient", "Failed to create PrimusControl task; falling back to Arduino loop()");
        }
    }
#endif
}

#if !defined(GAGGIMATE_SIM)
void PrimusControllerClient::controlTask(void *arg) {
    auto *self = static_cast<PrimusControllerClient *>(arg);
    const TickType_t interval = pdMS_TO_TICKS(10);
    TickType_t lastWake = xTaskGetTickCount();
    while (self->_controlTaskRunning) {
        self->controlStep();
        const TickType_t now = xTaskGetTickCount();
        if (static_cast<int32_t>(now - (lastWake + interval)) >= 0) {
            lastWake = now; // Avoid catch-up burst if delayed
        }
        vTaskDelayUntil(&lastWake, interval);
    }
    self->_controlTaskHandle = nullptr;
    vTaskDelete(nullptr);
}
#endif

void PrimusControllerClient::emitSystemReady() {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    if (!_connected) {
        _connected = true;
        _pendingCb.connPending = true;
        _pendingCb.connValue = true;
    }
    if (!_systemInfoSent) {
        _systemInfoSent = true;
        _pendingCb.sysInfoPending = true;
        _pendingCb.sysInfoHwName = (_primusModel == PrimusModel::KD360S) ? "WPM-Primus-KD360S" : "WPM-Primus-KD360X";
    }
}

void PrimusControllerClient::dispatchPendingCallbacks() {
    PendingCallbacks batch{};
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        batch = _pendingCb;
        _pendingCb = PendingCallbacks{};
    }

    if (batch.connPending && _connCb) {
        _connCb(batch.connValue);
    }
    if (batch.sysInfoPending && _systemInfoCb && batch.sysInfoHwName) {
        // Primus is dual-boiler (coffee + steam), pressure transducer, phase-dimmed pump
        _systemInfoCb(batch.sysInfoHwName, "1.0.0-primus", gm_proto::PROTOCOL_VERSION,
                      /*dimming=*/true, /*pressure=*/true, /*ledControl=*/false,
                      /*tof=*/false, /*dualBoiler=*/true, {});
    }
    if (batch.errorPending && _errorCb) {
        _errorCb(batch.errorCode);
    }
    if (batch.sensor.pending) {
        if (_sensorCb) {
            _sensorCb(batch.sensor.boilerC, batch.sensor.steamC, batch.sensor.pressureBar,
                      batch.sensor.puckFlowMlS, batch.sensor.flowMlS, batch.sensor.puckResistance,
                      batch.sensor.pumpDutyPct, batch.sensor.heaterPowerPct, batch.sensor.shotWaterMl);
        }
        if (_tankLevelCb) {
            _tankLevelCb(true, batch.sensor.tankOk);
        }
        if (_steamLevelCb) {
            // WPM Primus uses a steam thermoblock (not a refillable steam boiler);
            // coffee boiler level (pkt[24..25]) is handled internally by updateBoilerFillState().
            // Reporting true here causes GaggiMate Controller to trigger a 100% steam-boiler refill on wakeup!
            _steamLevelCb(false);
        }
    }
    bool btnPressed = false;
    while (batch.popButton(btnPressed)) {
        if (_buttonCb) {
            _buttonCb(0, btnPressed);
        }
    }
}

void PrimusControllerClient::loop() {
#if !defined(GAGGIMATE_SIM)
    if (_controlTaskRunning) {
        // Control/UART/PID runs independently in PrimusControl task;
        // dispatch UI/Controller/PluginManager callbacks safely on the Arduino loop() thread.
        dispatchPendingCallbacks();
        return;
    }
#endif
    controlStep();
    dispatchPendingCallbacks();
}

void PrimusControllerClient::controlStep() {
    if (!_initialized) {
        return;
    }
    pollUartRx();
    readLocalSensors();
    const uint32_t now = millis(); // Must be read AFTER pollUartRx() so now >= _lastRxAt

#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    // In QEMU/desktop sim without a physical power board, bring link up after 800ms
    // and emit simulated telemetry while still running stock Primus PID.
    if (!_connected && (now - _bootAt) > 800) {
        emitSystemReady();
    }
#else
    // Real hardware watchdog: if power board 'g' heartbeats stop, disconnect & cut outputs.
    bool linkLostNow = false;
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_connected && _lastRxAt > 0 && now > _lastRxAt && (now - _lastRxAt) > RX_TIMEOUT_MS) {
            _connected = false;
            _steamDispensing = false;
            _boilerFilling = false;
            _activeFault = PrimusFaultCode::LinkLost;
            _pendingCb.connPending = true;
            _pendingCb.connValue = false;
            linkLostNow = true;
        }
    }
    if (linkLostNow) {
        ESP_LOGE("PrimusClient", "Power board heartbeat lost (>%lums) - disconnecting!",
                 static_cast<unsigned long>(RX_TIMEOUT_MS));
    }
#endif

    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_steamDispensing && (now - _steamStartedAt) >= STEAM_MAX_DURATION_MS) {
            _steamDispensing = false;
            ESP_LOGI("PrimusClient", "Steam dispensing auto-stopped after %lus safety timeout",
                     static_cast<unsigned long>(STEAM_MAX_DURATION_MS / 1000UL));
        }
    }

    uint32_t txIntervalMs = TX_INTERVAL_MS;
    bool shouldSendTx = false;
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        txIntervalMs = getEffectiveTxIntervalMs();
        if (_rxReplyPending || (now - _lastTxAt >= txIntervalMs)) {
            _rxReplyPending = false;
            _lastTxAt = now;
            shouldSendTx = true;
        }
    }
    if (shouldSendTx) {
        sendTxPacket();

#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
        // Feed smooth simulated thermal/tank telemetry in QEMU/desktop sim when no physical power board is attached.
        if (_connected && (_lastRxAt == 0 || (now - _lastRxAt) > RX_TIMEOUT_MS)) {
            static float simBoiler = 26.0f;
            static float simSteam = 26.0f;
            static float simWaterMl = 0.0f;
            if (_brewBoilerActive) {
                simBoiler += (_brewTargetC - simBoiler) * 0.04f;
            } else {
                simBoiler += (25.0f - simBoiler) * 0.01f;
            }
            const float effSteamTarget = getEffectiveSteamTargetC();
            if (_steamBoilerActive && effSteamTarget > 0.0f) {
                simSteam += (effSteamTarget - simSteam) * 0.05f;
            } else {
                simSteam += (25.0f - simSteam) * 0.01f;
            }
            _boilerTempC = static_cast<uint8_t>(std::clamp(simBoiler, 0.0f, 150.0f));
            _steamTempC = static_cast<uint8_t>(std::clamp(simSteam, 0.0f, 220.0f));
            const bool pumpRunning = (_pumpPower > 0.5f || _targetPressure > 0.1f || _targetFlow > 0.05f);
            static float simFlow = 0.0f;
            if (pumpRunning) {
                const float dutyNorm = static_cast<float>(_lastPumpDuty) / 100.0f;
                const float targetSimP = dutyNorm * 11.5f;
                const float targetSimF = dutyNorm * 8.5f;
                _pressureBar += (targetSimP - _pressureBar) * 0.25f;
                simFlow += (targetSimF - simFlow) * 0.25f;
                if (_brewValveOpen) {
                    simWaterMl += simFlow * (static_cast<float>(txIntervalMs) / 1000.0f);
                }
            } else {
                _pressureBar *= 0.7f;
                simFlow *= 0.7f;
                simWaterMl = 0.0f;
            }
            _flowMlS = simFlow;
            const float puckRes = (_flowMlS > 0.05f) ? (_pressureBar / _flowMlS) : 0.0f;
            if (_sensorCb) {
                _sensorCb(simBoiler, simSteam, _pressureBar, _flowMlS, _flowMlS, puckRes,
                          static_cast<float>(_lastPumpDuty), _brewBoilerActive ? 100.0f : 0.0f, simWaterMl);
            }
            if (_volumetricCb && _brewValveOpen && simWaterMl > 0.0f) {
                _volumetricCb(simWaterMl);
            }
            if (_scaleCb) {
                const float simCupG = _brewValveOpen ? (simWaterMl * 0.85f) : 0.0f;
                _scaleCb(simCupG, simCupG, 0.0f, true, true);
            }
            if (_tankLevelCb) {
                _tankLevelCb(true, true);
            }
            if (_steamLevelCb) {
                _steamLevelCb(false);
            }
        }
#endif
    }
}

void PrimusControllerClient::pollUartRx() {
    if (!_uartPort) {
        return;
    }
    while (_uartPort->available() > 0) {
        const uint8_t b = static_cast<uint8_t>(_uartPort->read());
        if (_rxPos == 0) {
            if (b != 'g') {
                continue;
            }
            _rxBuf[_rxPos++] = b;
        } else if (_rxPos == 1) {
            if (b != 26) {
                _rxPos = (b == 'g') ? 1 : 0;
                continue;
            }
            _rxBuf[_rxPos++] = b;
        } else {
            _rxBuf[_rxPos++] = b;
            if (_rxPos == 28) {
                uint8_t sum = 0;
                for (size_t i = 0; i < 26; ++i) {
                    sum += _rxBuf[i];
                }
                if (_rxBuf[26] == sum && _rxBuf[27] == static_cast<uint8_t>(sum ^ 0xFF)) {
                    handleRxPacket(_rxBuf);
                }
                _rxPos = 0;
            }
        }
    }
}

void PrimusControllerClient::updateBoilerFillState(uint32_t now) {
    // KD360S boiler-fill state machine:
    // 1. Factory NVS Settings/BoilerWord == 17801 (0x4589) magic bypass -> skip auto-fill & unlock heater.
    // 2. Real wall-clock debounce (immune to UART packet jitter):
    // - Full confirm: waterLevelAdc >= 2500 continuously for 2000ms (stock 4 x 500ms).
    // - Low confirm: waterLevelAdc < 2500 continuously for 5000ms (stock 10 x 500ms), ONLY within the
    // first 30s startup window (stock startupCounter <= 29).
    // 3. Window expiry (> 30s) blocks NEW auto-fills (preventing hot ghost water), but does NOT blindly
    // set _boilerFilled = true.
    // 4. Active fill completion: probe >= 2500 for 2000ms OR deltaPulses >= 350
    // OR 30s active fill timer (paused while tank empty). If 30s expires with <30ml flow, lock heater OFF.
    if (_boilerWordMagicBypass || _coldBootFillCheckDone) {
        _boilerFilled = true;
        _boilerFilling = false;
        return;
    }

    if (_boilerFillFailed) {
        _boilerFilled = false;
        _boilerFilling = false;
        _boilerFillPaused = false;
        return;
    }

    // Never run fill pump while in Standby
    if (!_brewBoilerActive) {
        _boilerFilling = false;
        _boilerLowSinceMs = 0;
        _boilerFullSinceMs = 0;
        _boilerFillLastTickMs = 0;
        return;
    }

    if (_boilerCheckWindowStartMs == 0) {
        _boilerCheckWindowStartMs = now;
    }

    const bool is360s = (_primusModel == PrimusModel::KD360S);
    static constexpr uint16_t BOILER_FULL_ADC = 2500;          // Stockc: > 2499
    static constexpr uint32_t STARTUP_CHECK_WINDOW_MS = 30000; // Stock4: startupCounter <= 29
    static constexpr uint32_t LOW_CONFIRM_MS = 5000;           // Stockf: 10 x 500ms = 5s
    static constexpr uint32_t FULL_CONFIRM_MS = 2000;          // Stock8: 4 x 500ms = 2s
    const uint16_t fillMaxPulses = is360s ? 350u : 650u;       // KD360S: 350 (~341.5ml), KD360X: 650 (~634.1ml)
    const uint32_t fillMaxTimeMs = is360s ? 30000u : 90000u;   // KD360S: 30s (1200/20*0.5s), KD360X: 90s (3600/20*0.5s)

    if (!_boilerFilling) {
        if (_waterLevelAdc >= BOILER_FULL_ADC) {
            _boilerLowSinceMs = 0;
            if (_boilerFullSinceMs == 0) {
                _boilerFullSinceMs = now;
            } else if ((now - _boilerFullSinceMs) >= FULL_CONFIRM_MS) {
                _boilerFillPaused = false;
                _boilerFilled = true;
                _coldBootFillCheckDone = true;
                ESP_LOGI("PrimusClient", "Startup boiler full confirmed (2s stable, adc=%u, T=%uC)",
                         _waterLevelAdc, _boilerTempC);
            }
            return;
        }
        _boilerFullSinceMs = 0;

        // If a fill was paused mid-way due to empty water tank, resume cleanly preserving time & volume
        if (_boilerFillPaused) {
            if (!_tankEmpty) {
                _boilerFillPaused = false;
                _boilerFilling = true;
                _boilerFillLastTickMs = now;
                _boilerFillStartPulses = _flowPulses;
                ESP_LOGI("PrimusClient", "Resuming paused boiler fill (elapsed=%lums, accumPulses=%lu)",
                         static_cast<unsigned long>(_boilerFillActiveMs),
                         static_cast<unsigned long>(_boilerFillAccumPulses));
            }
            return;
        }

        if ((now - _boilerCheckWindowStartMs) > STARTUP_CHECK_WINDOW_MS) {
            // Startup 30s window expired: do NOT start new auto-fill, and do NOT blindly unlock heater!
            _boilerLowSinceMs = 0;
            return;
        }
        if (!_tankEmpty) {
            if (_boilerLowSinceMs == 0) {
                _boilerLowSinceMs = now;
            } else if ((now - _boilerLowSinceMs) >= LOW_CONFIRM_MS) {
                _boilerFilled = false; // Keep coffee boiler heater locked OFF during fill!
                _boilerFilling = true;
                _boilerFillPaused = false;
                _boilerFillActiveMs = 0;
                _boilerFillAccumPulses = 0;
                _boilerFillLastTickMs = now;
                _boilerFillStartPulses = _flowPulses;
                ESP_LOGW("PrimusClient", "Startup boiler empty (5s low, adc=%u, T=%uC) - starting safe auto-fill",
                         _waterLevelAdc, _boilerTempC);
            }
        } else {
            _boilerLowSinceMs = 0;
        }
        return;
    }

    const uint16_t curSegmentPulses = (_flowPulses >= _boilerFillStartPulses)
                                          ? static_cast<uint16_t>(_flowPulses - _boilerFillStartPulses)
                                          : _flowPulses;

    // Actively filling empty boiler (heaters remain locked OFF until confirmed full)
    if (_tankEmpty) {
        // Pause countdown & preserve accumulated volume + elapsed active time
        _boilerFillAccumPulses += curSegmentPulses;
        _boilerFilling = false;
        _boilerFillPaused = true;
        _boilerLowSinceMs = 0;
        _boilerFullSinceMs = 0;
        _boilerFillLastTickMs = 0;
        ESP_LOGW("PrimusClient", "Boiler fill paused (tank empty): saved elapsed=%lums, accumPulses=%lu",
                 static_cast<unsigned long>(_boilerFillActiveMs),
                 static_cast<unsigned long>(_boilerFillAccumPulses));
        return;
    }

    if (_boilerFillLastTickMs > 0 && now > _boilerFillLastTickMs) {
        _boilerFillActiveMs += std::min<uint32_t>(now - _boilerFillLastTickMs, 1000u);
    }
    _boilerFillLastTickMs = now;

    if (_waterLevelAdc >= BOILER_FULL_ADC) {
        if (_boilerFullSinceMs == 0) {
            _boilerFullSinceMs = now;
        } else if ((now - _boilerFullSinceMs) >= FULL_CONFIRM_MS) {
            _boilerFilling = false;
            _boilerFillPaused = false;
            _boilerFilled = true;
            _coldBootFillCheckDone = true;
            ESP_LOGI("PrimusClient", "Boiler fill complete (sensor stable 2s, adc=%u)", _waterLevelAdc);
            return;
        }
    } else {
        _boilerFullSinceMs = 0;
    }

    const uint32_t totalPulses = _boilerFillAccumPulses + curSegmentPulses;
    const float filledMl = static_cast<float>(totalPulses) * (2000.0f / 2050.0f);
    if (totalPulses >= fillMaxPulses) { // KD360S: 350 shifted pulses (~341.5ml), KD360X: 650 (~634.1ml)
        _boilerFilling = false;
        _boilerFillPaused = false;
        _boilerFilled = true;
        _coldBootFillCheckDone = true;
        ESP_LOGI("PrimusClient", "Boiler fill volume reached (pulses=%lu, vol=%.1fml, elapsed=%lums)",
                 static_cast<unsigned long>(totalPulses), filledMl, static_cast<unsigned long>(_boilerFillActiveMs));
    } else if (_boilerFillActiveMs >= fillMaxTimeMs) {
        // Active fill elapsed without reaching full sensor or max volume -> keep heater LOCKED OFF!
        _boilerFilling = false;
        _boilerFillPaused = false;
        _boilerFilled = false;
        _boilerFillFailed = true;
        ESP_LOGE("PrimusClient", "Boiler fill TIMEOUT (%lus, pulses=%lu, vol=%.1fml) - heater LOCKED OFF!",
                 static_cast<unsigned long>(fillMaxTimeMs / 1000u), static_cast<unsigned long>(totalPulses), filledMl);
    }
}

bool PrimusControllerClient::updateSafetyMonitors(uint32_t now, bool linkHealthy, bool brewActive,
                                                  bool boilerHeaterOn, float boilerTargetComp) {
    if (!linkHealthy) {
        _severeOverheatStartMs = 0;
        _boilerStallStartMs = 0;
        return false;
    }

    bool fireRunawayError = false;
    // 1. Severe overheat safeguard (SSR stuck closed / dry-boil: B>=112C, G>=115C, S>=213C for 2.0s)
    const bool anyOverheat = (_boilerTempC >= 112 || _groupTempC >= 115 || _steamTempC >= 213);
    if (anyOverheat) {
        if (_severeOverheatStartMs == 0) {
            _severeOverheatStartMs = now;
        } else if (!_severeOverheatLatched && (now - _severeOverheatStartMs) >= 2000u) {
            _severeOverheatLatched = true;
            ESP_LOGE("PrimusClient", "SEVERE OVERHEAT locked out (B=%uC G=%uC S=%uC)!",
                     _boilerTempC, _groupTempC, _steamTempC);
            fireRunawayError = true;
        }
    } else {
        _severeOverheatStartMs = 0;
    }

    // 3. Coffee boiler idle preheat stall watchdog (100% SSR ON for 90s during idle preheat with <2C rise)
    if (!brewActive && boilerHeaterOn && static_cast<float>(_boilerTempC) < (boilerTargetComp - 5.0f)) {
        if (_boilerStallStartMs == 0) {
            _boilerStallStartMs = now;
            _boilerStallStartTempC = _boilerTempC;
        } else if (_boilerTempC >= static_cast<uint8_t>(_boilerStallStartTempC + 2)) {
            _boilerStallStartMs = now;
            _boilerStallStartTempC = _boilerTempC;
        } else if (!_boilerStallFault && (now - _boilerStallStartMs) >= 90000u) {
            _boilerStallFault = true;
            ESP_LOGE("PrimusClient", "Coffee boiler heating STALL (90s full ON, T=%uC -> %uC)!",
                     _boilerStallStartTempC, _boilerTempC);
        }
    } else {
        _boilerStallStartMs = 0;
    }

    // Resolve highest-priority active fault
    PrimusFaultCode nextFault = PrimusFaultCode::None;
    if (_pbStatus == 3 || (_pbFaultMask & 0x0001u) != 0) {
        nextFault = PrimusFaultCode::AcError;
    } else if ((_pbFaultMask & 0x0002u) != 0) {
        nextFault = (_waterLevelAdc <= 2499 && _boilerTempC >= 150) ? PrimusFaultCode::BoilerEmptyOverheat
                                                                    : PrimusFaultCode::BoilerNtcError;
    } else if ((_pbFaultMask & 0x0004u) != 0) {
        nextFault = PrimusFaultCode::GroupNtcError;
    } else if ((_pbFaultMask & 0x0008u) != 0) {
        nextFault = PrimusFaultCode::SteamNtcError;
    } else if (_severeOverheatLatched) {
        nextFault = PrimusFaultCode::SevereOverheat;
    } else if ((_pbFaultMask & 0x0100u) != 0 || _boilerStallFault) {
        nextFault = PrimusFaultCode::BoilerHeaterFail;
    } else if ((_pbFaultMask & 0x0200u) != 0) {
        nextFault = PrimusFaultCode::SteamHeaterFail;
    } else if ((_pbFaultMask & 0x0400u) != 0) {
        nextFault = PrimusFaultCode::GroupHeaterFail;
    } else if (_boilerFillFailed) {
        nextFault = PrimusFaultCode::BoilerFillFailed;
    }
    _activeFault = nextFault;
    return fireRunawayError;
}

void PrimusControllerClient::handleRxPacket(const uint8_t *pkt) {
    const uint32_t now = millis();
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    _lastRxAt = now;
    _rxReplyPending = true; // Stock KD360S4: immediately reply 'v' on every valid 'g' packet
    _pbStatus = pkt[2];
    _pbFaultMask = static_cast<uint16_t>(pkt[3] | (pkt[4] << 8));
    _boilerTempC = pkt[5];
    _groupTempC = pkt[7];
    _steamTempC = pkt[8];
    // Stock KD360S UART packet layout:
    // - pkt[9..12] is an IEEE-754 little-endian float32 real-time flow rate (ml/s) from the power board.
    // - pkt[17..18] >> 1 is shifted flowmeter pulses, with exact stock calibration 2050 raw pulses/L
    // (1000/2050 ml per raw pulse => 2000/2050 = 0.9756 ml per shifted pulse).
    float pbFlow = 0.0f;
    memcpy(&pbFlow, &pkt[9], sizeof(float));
    const uint16_t pulses = static_cast<uint16_t>((pkt[17] | (pkt[18] << 8)) >> 1);
    float pulseFlow = _flowMlS;
    if (_prevFlowMs > 0 && now > _prevFlowMs) {
        const float dt = static_cast<float>(now - _prevFlowMs) / 1000.0f;
        if (dt >= 0.02f) {
            uint16_t dp = 0;
            if (pulses >= _prevFlowPulses) {
                const uint16_t diff = static_cast<uint16_t>(pulses - _prevFlowPulses);
                if (diff <= 200) {
                    dp = diff;
                }
            }
            constexpr float STOCK_ML_PER_SHIFTED_PULSE = 2000.0f / 2050.0f;
            pulseFlow = std::clamp((static_cast<float>(dp) * STOCK_ML_PER_SHIFTED_PULSE) / dt, 0.0f, 20.0f);
        }
    }
    const float rawFlow = (std::isfinite(pbFlow) && pbFlow >= 0.0f && pbFlow <= 20.0f) ? pbFlow : pulseFlow;
    _flowMlS = _flowMlS * 0.4f + rawFlow * 0.6f;
    if (_flowMlS < 0.01f) {
        _flowMlS = 0.0f;
    }
    const bool brewingNow = _brewValveOpen || (_pumpPower > 0.5f || _targetPressure > 0.1f || _targetFlow > 0.05f);
    if (brewingNow && !_prevBrewActive) {
        _shotWaterMl = 0.0f;
    }
    if (brewingNow && _prevFlowMs > 0 && now > _prevFlowMs) {
        const float dt = std::min(static_cast<float>(now - _prevFlowMs) / 1000.0f, 0.5f);
        _shotWaterMl += _flowMlS * dt;
    }
    _prevBrewActive = brewingNow;
    _prevFlowPulses = pulses;
    _prevFlowMs = now;
    _flowPulses = pulses;

    // Digital switch/sensor inputs pkt[19..22]:
    // RX[19]=inputs[0], RX[20]=inputs[1] (factory steam test), RX[21]=inputs[2], RX[22]=inputs[3] (KD360S water tank empty!)
    bool rx19_22Changed = false;
    for (int i = 0; i < 4; ++i) {
        _rxRaw19_22[i] = pkt[19 + i];
        _alarmBits[i] = (pkt[19 + i] == '1');
        if (_rxRaw19_22[i] != _prevRxRaw19_22[i]) {
            _prevRxRaw19_22[i] = _rxRaw19_22[i];
            rx19_22Changed = true;
        }
    }
    if (rx19_22Changed) {
        ESP_LOGI("PrimusClient", "[PRIMUS_RX] RX19=%c RX20=%c RX21=%c RX22=%c",
                 _rxRaw19_22[0], _rxRaw19_22[1], _rxRaw19_22[2], _rxRaw19_22[3]);
    }

    // Stock KD360S water tank empty filter:
    // - KD360S uses RX[22] == '1' as physical water tank empty sensor.
    // When idle/not brewing: immediate detection.
    // When brewing: allows finishing shot on line water unless (P<1.0 bar && F<1.0 ml/s) OR (F<0.1 ml/s for 3.0s).
    // - KD360X uses RX[22] for '@'/'A'/'Z' board flags and skips that mid-brew branch,
    // so KD360X relies on the dry-run safeguard below.
    if (_primusModel == PrimusModel::KD360S) {
        const bool rx22Empty = _alarmBits[3]; // pkt[22] == '1'
        if (!brewingNow) {
            _rx22BrewDrySinceMs = 0;
            _sensorTankEmpty = rx22Empty;
        } else if (!rx22Empty) {
            _rx22BrewDrySinceMs = 0;
            _sensorTankEmpty = false;
        } else {
            if (_flowMlS < 0.1f) {
                if (_rx22BrewDrySinceMs == 0) {
                    _rx22BrewDrySinceMs = now;
                }
            } else {
                _rx22BrewDrySinceMs = 0;
            }
            if ((_pressureBar < 1.0f && _flowMlS < 1.0f) ||
                (_rx22BrewDrySinceMs > 0 && (now - _rx22BrewDrySinceMs) >= 3000u)) {
                _sensorTankEmpty = true;
            }
        }
    } else {
        _rx22BrewDrySinceMs = 0;
        _sensorTankEmpty = false;
    }

    // Independent dry-run empty-tank safeguard:
    // When pump duty >= 25% with near-zero flow (<0.25 ml/s) AND low pressure (<1.5 bar,
    // ruling out a choked fine-grind puck which builds 4-9 bar!) for >= 2.5s, latch empty-tank fault.
    if (_lastPumpDuty >= 25 && _pressureBar < 1.5f && _flowMlS < 0.25f) {
        if (_dryRunStartMs == 0) {
            _dryRunStartMs = now;
        } else if (!_dryRunTankEmpty && (now - _dryRunStartMs) >= 2500u) {
            _dryRunTankEmpty = true;
            ESP_LOGW("PrimusClient", "Water tank empty detected (dry-run 2.5s: duty=%u%% P=%.2f F=%.2f)",
                     _lastPumpDuty, _pressureBar, _flowMlS);
        }
    } else {
        _dryRunStartMs = 0;
        if (_flowMlS >= 0.35f) {
            _dryRunTankEmpty = false;
        }
    }
    _tankEmpty = _sensorTankEmpty || _dryRunTankEmpty;

    _pbEcho23 = pkt[23];
    // Physical steam button/switch edge reported by power board in pkt[23].
    // Safety: NEVER auto-start steam from Standby or when steam boiler is disabled/faulted/tank empty!
    if (!_pbEcho23Init) {
        _prevPbEcho23 = _pbEcho23;
        _pbEcho23Init = true;
    } else if (_pbEcho23 != _prevPbEcho23) {
        _prevPbEcho23 = _pbEcho23;
        if (_pbEcho23 != 0) {
            if (_steamDispensing) {
                setSteamDispensing(false);
            } else if (_connected && _steamBoilerActive && !_tankEmpty && (_pbFaultMask & 0x0009u) == 0) {
                setSteamDispensing(true);
            }
        }
    }
    _waterLevelAdc = static_cast<uint16_t>(pkt[24] | (pkt[25] << 8));

    // Hardware fault reporting:
    // pkt[2]==3 or bit0=AC ERR, bit1=boiler NTC/empty-overheat, bit2=group NTC, bit3=steam NTC,
    // bit8=boiler heater fail, bit9=steam heater fail, bit10=group heater fail
    if (_activeFault == PrimusFaultCode::LinkLost) {
        _activeFault = PrimusFaultCode::None;
    }
    const bool acStatusChanged = ((_pbStatus == 3) != (_prevPbStatus == 3));
    _prevPbStatus = _pbStatus;
    if (acStatusChanged || (_pbFaultMask & 0x070Fu) != (_prevFaultMask & 0x070Fu)) {
        _prevFaultMask = _pbFaultMask;
        if (_pbStatus == 3 || (_pbFaultMask & 0x070Fu)) {
            ESP_LOGE("PrimusClient", "Power board fault st=%u mask=0x%04X (B=%uC G=%uC S=%uC wl=%u)",
                     _pbStatus, _pbFaultMask, _boilerTempC, _groupTempC, _steamTempC, _waterLevelAdc);
            if (_pbStatus == 3 || (_pbFaultMask & 0x0209u)) {
                _steamDispensing = false;
            }
            if (_pbStatus == 3 || (_pbFaultMask & 0x000Fu)) {
                _pendingCb.errorPending = true;
                _pendingCb.errorCode = ERROR_CODE_RUNAWAY;
            }
        }
    }

    updateBoilerFillState(now);
    emitSystemReady();

    // Estimate puck flow via compliance mass-balance (matching upstream NayrodPID equation):
    //   Q_puck = clamp(Q_pump - (C0 / max(0.5, P)) * dP/dt, 0, 20)
    // C0 = 0.85 mL fitted for Primus small-headspace group; active only while brew solenoid is open
    // so 3-way solenoid depressurization into the drip tray never causes a false puck-flow spike.
    if (_brewValveOpen) {
        if (_puckFlowLastMs == 0 || now <= _puckFlowLastMs || (now - _puckFlowLastMs) > 1000u) {
            _puckPrevPressBar = _pressureBar;
            _puckPressRateBarS = 0.0f;
            _puckFlowMlS = _flowMlS;
            _puckFlowLastMs = now;
        } else {
            const float dtS = static_cast<float>(now - _puckFlowLastMs) / 1000.0f;
            if (dtS >= 0.04f) {
                const float rawDpDt = std::clamp((_pressureBar - _puckPrevPressBar) / dtS, -15.0f, 15.0f);
                const float alphaDp = dtS / (0.25f + dtS);
                _puckPressRateBarS += alphaDp * (rawDpDt - _puckPressRateBarS);
                _puckPrevPressBar = _pressureBar;
                _puckFlowLastMs = now;

                const float cEff = 0.85f / std::max(0.5f, _pressureBar);
                const float rawPuckFlow = std::clamp(_flowMlS - cEff * _puckPressRateBarS, 0.0f, 20.0f);
                const float alphaQ = dtS / (0.35f + dtS);
                _puckFlowMlS += alphaQ * (rawPuckFlow - _puckFlowMlS);
                if (_puckFlowMlS < 0.02f && _flowMlS < 0.02f && std::fabs(_puckPressRateBarS) < 0.1f) {
                    _puckFlowMlS = 0.0f;
                }
            }
        }
    } else {
        _puckFlowMlS = 0.0f;
        _puckPressRateBarS = 0.0f;
        _puckPrevPressBar = _pressureBar;
        _puckFlowLastMs = 0;
    }

    // Compute smoothed puck resistance (s*sqrt(bar)/mL), matching upstream GaggiMate convention
    // Guard against division by zero / pre-saturation spikes with pressure > 0.8 bar and puck flow > 0.15 ml/s
    if (_brewValveOpen && _pressureBar > 0.8f && _puckFlowMlS > 0.15f) {
        const float rawRes = std::min(25.0f, std::sqrt(_pressureBar) / _puckFlowMlS);
        _puckResistance = (_puckResistance <= 0.01f) ? rawRes : (0.75f * _puckResistance + 0.25f * rawRes);
    } else if (!_brewValveOpen || _pressureBar <= 0.5f) {
        _puckResistance = 0.0f;
    }

    // Publish latest telemetry snapshot for Arduino loop() to dispatch to Controller/PluginManager
    const float dispOffset = (_boilerTempC >= 40) ? ((_primusModel == PrimusModel::KD360S) ? 3.0f : 4.0f) : 0.0f;
    _pendingCb.sensor.pending = true;
    _pendingCb.sensor.boilerC = std::max(0.0f, static_cast<float>(_boilerTempC) - dispOffset);
    _pendingCb.sensor.steamC = static_cast<float>(_steamTempC);
    _pendingCb.sensor.pressureBar = _pressureBar;
    _pendingCb.sensor.flowMlS = _flowMlS;
    _pendingCb.sensor.puckFlowMlS = _puckFlowMlS;
    _pendingCb.sensor.puckResistance = _puckResistance;
    _pendingCb.sensor.pumpDutyPct = static_cast<float>(_lastPumpDuty);
    _pendingCb.sensor.heaterPowerPct = (_brewBoilerActive && _boilerFilled && !(_pbFaultMask & 0x0003u)) ? 100.0f : 0.0f;
    _pendingCb.sensor.shotWaterMl = _shotWaterMl;
    _pendingCb.sensor.tankOk = !_tankEmpty;
}

#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
volatile int PrimusControllerClient::qemuPaddleAdc = 3500;
volatile int PrimusControllerClient::qemuPressureAdc = 918;
#endif

void PrimusControllerClient::readLocalSensors() {
    // Pressure transducer on GPIO19: bar = adc * PressureSlope + PresIntercept
#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    const int rawP = qemuPressureAdc;
    const int rawPad = qemuPaddleAdc;
#else
    // 16x oversampling (~0.64ms on ESP32-S3) cuts ADC2 Wi-Fi jitter in half without adding PID lag
    int32_t sumP = 0;
    for (int i = 0; i < 16; ++i) {
        sumP += analogRead(PIN_PRESSURE_ADC);
    }
    const int rawP = static_cast<int>(sumP / 16);
    const int rawPad = (analogRead(PIN_PADDLE_ADC) + analogRead(PIN_PADDLE_ADC) +
                        analogRead(PIN_PADDLE_ADC) + analogRead(PIN_PADDLE_ADC)) / 4;
#endif
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    _lastRawPressureAdc = rawP;
    // Mild first-order EMA (alpha=0.35 @ 50Hz => tau ~45ms, ~15x faster than hydraulic response)
    static float s_filtPressureAdc = -1.0f;
    if (s_filtPressureAdc < 0.0f) {
        s_filtPressureAdc = static_cast<float>(rawP);
    } else {
        s_filtPressureAdc = s_filtPressureAdc * 0.65f + static_cast<float>(rawP) * 0.35f;
    }
    // Factory linear calibration (raw * PressureSlope + PresIntercept) with smart low-pressure deadzone:
    // Replaces stock MinPressureADC=540 (~1.30 bar) hard cutoff so 0.20..1.29 bar is smoothly measured
    // during bloom, low-flow tails, and filter/turbo profiles while keeping idle rock-solid at 0.0 bar.
    auto calcSmoothBar = [this](float adc) -> float {
        const float bar = adc * _pressureSlope + _presIntercept;
        const float deadzone = _brewValveOpen ? 0.20f : 0.30f;
        if (bar < deadzone) {
            return 0.0f;
        }
        // Stock KD360S5..0: clamp displayed pressure at 15.0 bar (mechanical OPV handles relief)
        return std::clamp(bar, 0.0f, 15.0f);
    };
#if !defined(QEMU_BUILD) && !defined(GAGGIMATE_SIM)
    _pressureBar = calcSmoothBar(s_filtPressureAdc);
#else
    if (_pumpPower <= 0.5f && _targetPressure <= 0.1f && _targetFlow <= 0.05f) {
        _pressureBar = calcSmoothBar(static_cast<float>(rawP));
    }
#endif

    // Paddle potentiometer on GPIO4:
    // Stock idle confirm is MaxPaddle - 25..49; stock engage is MaxPaddle - 49 (and baseline - 75).
    // Safety interlock: NEVER trigger brew on boot until paddle has been observed at idle first!
    _lastRawPaddleAdc = rawPad;
    const int paddleSpan = std::max(200, static_cast<int>(_maxPaddleAdc) - static_cast<int>(_minPaddleAdc));
    // In profile (curve) mode, require a deliberate ~25% push to start and <10% return to stop/reset
    // so ADC jitter or accidental bumps never trigger ghost brews. In stepless manual mode, keep stock sensitivity.
    const bool profileSwitchMode = (_manualMode == ManualControlMode::Off);
    const int engageDelta = profileSwitchMode ? std::max(120, paddleSpan / 4) : 65;
    const int releaseDelta = profileSwitchMode ? std::max(60, paddleSpan / 10) : 45;
    const int idleThreshold = static_cast<int>(_maxPaddleAdc) - releaseDelta;
    const int engageThreshold = static_cast<int>(_maxPaddleAdc) - engageDelta;
    const int releaseThreshold = static_cast<int>(_maxPaddleAdc) - releaseDelta;

    if (!_paddleEnabled) {
        _paddleEngageStableCnt = 0;
        _paddleRatio = 0.0f;
        if (_paddleBrewActive) {
            _paddleBrewActive = false;
            _pendingCb.pushButton(false);
        }
    } else if (!_paddleIdleSeen) {
        if (rawPad >= idleThreshold) {
            if (++_paddleIdleStableCnt >= 15) {
                _paddleIdleSeen = true;
                ESP_LOGI("PrimusClient", "Paddle idle confirmed (adc=%d, range=%u..%u)", rawPad, _minPaddleAdc, _maxPaddleAdc);
            }
        } else {
            _paddleIdleStableCnt = 0;
        }
        _paddleRatio = 0.0f;
    } else if (!_brewBoilerActive) {
        // Safety: NEVER trigger brew from paddle while in Standby
        _paddleEngageStableCnt = 0;
        _paddleRatio = 0.0f;
        if (_paddleBrewActive) {
            _paddleBrewActive = false;
            _pendingCb.pushButton(false);
        }
    } else {
        if (rawPad > 200 && rawPad < engageThreshold) {
            const float span = static_cast<float>(std::max(100, engageThreshold - static_cast<int>(_minPaddleAdc)));
            _paddleRatio = std::clamp(static_cast<float>(engageThreshold - rawPad) / span, 0.0f, 1.0f);
        } else {
            _paddleRatio = 0.0f;
        }
        if (_manualMode == ManualControlMode::Pressure || _manualMode == ManualControlMode::Flow) {
            const int maxSteps = (_manualMode == ManualControlMode::Flow) ? 80 : 90;
            if (_paddleRatio <= 0.01f) {
                if (!_manualTouchControl) {
                    _manualQuantizedStep = 0;
                }
            } else {
                _manualTouchControl = false;
                const float rawSteps = _paddleRatio * static_cast<float>(maxSteps);
                // +/-0.25 step hysteresis prevents jitter on 0.1-unit boundaries
                while (_manualQuantizedStep < maxSteps &&
                       rawSteps >= (static_cast<float>(_manualQuantizedStep) + 0.75f)) {
                    ++_manualQuantizedStep;
                }
                while (_manualQuantizedStep > 0 &&
                       rawSteps <= (static_cast<float>(_manualQuantizedStep) - 0.75f)) {
                    --_manualQuantizedStep;
                }
            }
        }

        bool nextActive = _paddleBrewActive;
        if (!_paddleBrewActive) {
            if (rawPad > 200 && rawPad < engageThreshold) {
                if (++_paddleEngageStableCnt >= 2) {
                    nextActive = true;
                }
            } else {
                _paddleEngageStableCnt = 0;
            }
        } else if (rawPad >= releaseThreshold) {
            _paddleEngageStableCnt = 0;
            nextActive = false;
        }
        if (nextActive != _paddleBrewActive) {
            _paddleBrewActive = nextActive;
            ESP_LOGI("PrimusClient", "Paddle brew %s (adc=%d, engage<%d, release>=%d)",
                     _paddleBrewActive ? "ENGAGED" : "RELEASED", rawPad, engageThreshold, releaseThreshold);
            _pendingCb.pushButton(_paddleBrewActive);
        }
    }
}

// PID_v1 methods for pump pressure/flow control
void PrimusControllerClient::StockPrimusPid::setTunings(float newKp, float newKi, float newKd) {
    if (newKp < 0.0f || newKi < 0.0f || newKd < 0.0f) {
        return;
    }
    dispKp = newKp;
    dispKi = newKi;
    dispKd = newKd;
    const float sampleSec = static_cast<float>(sampleTimeMs) / 1000.0f;
    kp = newKp;
    ki = newKi * sampleSec;
    kd = (sampleSec > 0.0f) ? (newKd / sampleSec) : 0.0f;
}

void PrimusControllerClient::StockPrimusPid::setSampleTime(uint32_t newSampleTimeMs) {
    if (newSampleTimeMs == 0) {
        return;
    }
    if (sampleTimeMs > 0 && newSampleTimeMs != sampleTimeMs) {
        const float ratio = static_cast<float>(newSampleTimeMs) / static_cast<float>(sampleTimeMs);
        ki *= ratio;
        kd /= ratio;
    }
    sampleTimeMs = newSampleTimeMs;
}

void PrimusControllerClient::StockPrimusPid::setOutputLimits(float minVal, float maxVal) {
    if (minVal >= maxVal) {
        return;
    }
    outMin = minVal;
    outMax = maxVal;
    if (inAuto) {
        output = std::clamp(output, outMin, outMax);
        outputSum = std::clamp(outputSum, outMin, outMax);
    }
}

void PrimusControllerClient::StockPrimusPid::initialize(float currentInput, uint32_t nowMs) {
    deadband = 0.1f;
    outputSum = std::clamp(output, outMin, outMax);
    lastInput = currentInput;
    lastTimeMs = nowMs - sampleTimeMs; // allow immediate compute on first tick
}

void PrimusControllerClient::StockPrimusPid::setMode(bool autoMode, float currentInput, uint32_t nowMs) {
    if (autoMode && !inAuto) {
        initialize(currentInput, nowMs);
    }
    inAuto = autoMode;
}

bool PrimusControllerClient::StockPrimusPid::compute(float setpoint, float input, uint32_t nowMs) {
    if (!inAuto) {
        return false;
    }
    if ((nowMs - lastTimeMs) < sampleTimeMs) {
        return false;
    }
    // Smooth shrinkage deadband
    const float rawErr = setpoint - input;
    float err = 0.0f;
    if (std::fabs(rawErr) >= deadband) {
        err = (rawErr > 0.0f) ? (rawErr - deadband) : (rawErr + deadband);
    }
    // Derivative on measurement, P_ON_E + DIRECT
    const float dInput = input - lastInput;
    outputSum = std::clamp(outputSum + ki * err, outMin, outMax);
    output = std::clamp(kp * err + outputSum - kd * dInput, outMin, outMax);
    lastInput = input;
    lastTimeMs = nowMs;
    return true;
}

void PrimusControllerClient::updateStockPidGains() {
    if (_pidTuning.overrideEnabled) {
        _pidGains[0] = _pidTuning.pressKp;
        _pidGains[1] = _pidTuning.pressKi;
        _pidGains[2] = _pidTuning.pressKd;
        _pidGains[3] = _pidTuning.pressKp;
        _pidGains[4] = _pidTuning.pressHighKi;
        _pidGains[5] = _pidTuning.pressKd;
        return;
    }
    if (_primusModel == PrimusModel::KD360S) {
        // Well-damped KD360S pressure gains (softer Stage-3 Ki + mild Kd, paired with 100ms predictive brake)
        const float highKi = (_pumpGainLevel == 0) ? 0.8f : ((_pumpGainLevel == 1) ? 1.2f : 1.6f);
        _pidGains[0] = 2.0f;
        _pidGains[1] = 0.7f;
        _pidGains[2] = 0.25f;
        _pidGains[3] = 2.0f;
        _pidGains[4] = highKi;
        _pidGains[5] = 0.25f;
        return;
    }
    // Stock KD360X pressure PID: primary (3.0m, 1.0m, 0.0), high-I (3.0m, 6.0m, 0.0)
    const float m = getPumpGainMultiplier();
    _pidGains[0] = 3.0f * m;
    _pidGains[1] = 1.0f * m;
    _pidGains[2] = 0.0f;
    _pidGains[3] = 3.0f * m;
    _pidGains[4] = 6.0f * m;
    _pidGains[5] = 0.0f;
}

void PrimusControllerClient::configureStockPressurePid(uint32_t nowMs) {
    // + entry
    updateStockPidGains();
    const bool isManualPress = (_manualMode == ManualControlMode::Pressure || _manualMode == ManualControlMode::ConstPressure);
    const uint32_t defaultSampleMs = (_primusModel == PrimusModel::KD360S) ? 100u : (isManualPress ? 200u : 300u);
    const uint32_t sampleMs = _pidTuning.overrideEnabled ? static_cast<uint32_t>(_pidTuning.pressSampleMs) : defaultSampleMs;
    _pumpPid.setSampleTime(sampleMs);
    _pumpPid.setOutputLimits(0.0f, 100.0f);
    _pumpPid.output = static_cast<float>(_lastPumpDuty);
    _pumpPid.setMode(false, _pressureBar, nowMs);
    _pumpPid.setMode(true, _pressureBar, nowMs);
    _pumpPid.setDeadband((_primusModel == PrimusModel::KD360S) ? 0.12f : 0.10f);
    _pumpPid.setOutputSum(static_cast<float>(_lastPumpDuty));
    _pumpPid.setTunings(_pidGains[0], _pidGains[1], _pidGains[2]);
    _flowCapPid.reset();
    _pressureStage = 0;
    _pressureStageStartMs = nowMs;
    _pressureStableStartMs = 0;
    _prevPressForRate = _pressureBar;
    _prevPressRateMs = nowMs;
    _pressRateBarS = 0.0f;
    _activeInnerLoop = ActiveInnerLoop::Pressure;
}

void PrimusControllerClient::configureStockFlowPid(uint32_t nowMs) {
    const bool isManualFlow = (_manualMode == ManualControlMode::Flow || _manualMode == ManualControlMode::ConstFlow);
    const uint32_t defaultSampleMs = isManualFlow ? 200u : ((_primusModel == PrimusModel::KD360S) ? 250u : 500u);
    const uint32_t sampleMs = _pidTuning.overrideEnabled ? static_cast<uint32_t>(_pidTuning.flowSampleMs) : defaultSampleMs;
    const float flowMax = getEffectiveFlowMaxDuty();
    _flowPrimed = (_flowMlS >= 0.3f);
    const float stageMax = _flowPrimed ? flowMax : std::min(flowMax, 60.0f);
    _pumpPid.setSampleTime(sampleMs);
    _pumpPid.setOutputLimits(1.0f, stageMax);
    float initDuty = static_cast<float>(_lastPumpDuty);
    if (isManualFlow && initDuty < 10.0f) {
        // Gentle non-overshooting startup seed so paddle flow responds immediately without integral windup oscillation
        const float seedTarget = (_manualMode == ManualControlMode::ConstFlow)
                                     ? _constFlowTarget
                                     : ((_paddleBrewActive && _paddleRatio > 0.0f) ? (8.0f * _paddleRatio) : 2.5f);
        initDuty = std::clamp(seedTarget * 5.0f, 12.0f, 35.0f);
    }
    _pumpPid.output = std::clamp(initDuty, 1.0f, stageMax);
    _pumpPid.setMode(false, _flowMlS, nowMs);
    _pumpPid.setMode(true, _flowMlS, nowMs);
    _pumpPid.setDeadband(0.1f);
    if (_pidTuning.overrideEnabled) {
        _flowSteadyKp = _pidTuning.flowKp;
        _flowSteadyKi = _pidTuning.flowKi;
        _flowSteadyKd = _pidTuning.flowKd;
    } else if (isManualFlow) {
        _flowSteadyKp = 1.8f;
        _flowSteadyKi = 1.8f;
        _flowSteadyKd = 0.35f;
    } else if (_primusModel == PrimusModel::KD360S) {
        // Well-damped KD360S steady flow gains (verified flat on real shots with 100% cap)
        _flowSteadyKp = 1.8f;
        _flowSteadyKi = 2.0f;
        _flowSteadyKd = 0.35f;
    } else {
        // Stock KD360X flow PID: (3.0m, 3.0m, 0.15m)
        const float m = getPumpGainMultiplier();
        _flowSteadyKp = 3.0f * m;
        _flowSteadyKi = 3.0f * m;
        _flowSteadyKd = 0.15f * m;
    }
    // Stage 1: cap duty <= 60% and hold Ki <= 0.8 until flow >= 0.3 ml/s
    // to prevent integral windup & 100% startup overshoot during flowmeter dead-time.
    const float initKi = _flowPrimed ? _flowSteadyKi : std::min(_flowSteadyKi, 0.8f);
    _pumpPid.setTunings(_flowSteadyKp, initKi, _flowSteadyKd);
    _pressCapPid.reset();
    _activeInnerLoop = ActiveInnerLoop::Flow;
}

void PrimusControllerClient::resetPumpPid() {
    _softLimiterActive = false;
    if (_wasPumpOn || _activeInnerLoop != ActiveInnerLoop::None) {
        _pumpPid.reset();
        _flowCapPid.reset();
        _pressCapPid.reset();
        _activeInnerLoop = ActiveInnerLoop::None;
        _pressureStage = 0;
        _pressureStableStartMs = 0;
        _prevPressForRate = 0.0f;
        _prevPressRateMs = 0;
        _pressRateBarS = 0.0f;
        _flowPrimed = false;
        _wasPumpOn = false;
    }
}

uint8_t PrimusControllerClient::computePumpDuty(uint32_t nowMs) {
    const bool pumpOn = (_pumpPower > 0.5f || _targetPressure > 0.1f || _targetFlow > 0.05f);
    if (!pumpOn) {
        resetPumpPid();
        return 0;
    }

    // Determine which stock inner loop applies based on GaggiMate upper-layer command
    ActiveInnerLoop desiredLoop = ActiveInnerLoop::DirectPower;
    float targetP = 0.0f;
    float targetF = 0.0f;
    float flowPressureCap = 0.0f;
    float pressureFlowCap = 0.0f;

    const bool manualOverride = (_manualMode != ManualControlMode::Off) && !_manualPreinfusionActive;
    if (manualOverride && _manualMode == ManualControlMode::Pressure) {
        desiredLoop = ActiveInnerLoop::Pressure;
        targetP = static_cast<float>(_manualQuantizedStep) * MANUAL_STEP;
        if (targetP < 0.1f) {
            resetPumpPid();
            _lastManualTargetP = 0.0f;
            return 0;
        }
        if (_waterFlowLimit && _manualFlowCap > 0.05f) {
            pressureFlowCap = _manualFlowCap;
        }
    } else if (manualOverride && _manualMode == ManualControlMode::ConstPressure) {
        desiredLoop = ActiveInnerLoop::Pressure;
        targetP = _constPressureTarget;
    } else if (manualOverride && _manualMode == ManualControlMode::Flow) {
        desiredLoop = ActiveInnerLoop::Flow;
        targetF = static_cast<float>(_manualQuantizedStep) * MANUAL_STEP;
        if (targetF < 0.1f) {
            resetPumpPid();
            return 0;
        }
        flowPressureCap = 9.5f;
    } else if (manualOverride && _manualMode == ManualControlMode::ConstFlow) {
        desiredLoop = ActiveInnerLoop::Flow;
        targetF = _constFlowTarget;
        if (_waterFlowLimit) {
            targetF = std::min(targetF, 3.5f);
        }
    } else if (_pumpMode == PumpControlMode::Pressure) {
        desiredLoop = ActiveInnerLoop::Pressure;
        targetP = _targetPressure;
        if (_targetFlow > 0.05f) {
            pressureFlowCap = _targetFlow;
        }
    } else if (_pumpMode == PumpControlMode::Flow) {
        desiredLoop = ActiveInnerLoop::Flow;
        targetF = _targetFlow;
        if (_waterFlowLimit) {
            targetF = std::min(targetF, 3.5f);
        }
        if (_targetPressure > 0.1f) {
            flowPressureCap = _targetPressure;
        }
    } else {
        desiredLoop = ActiveInnerLoop::DirectPower;
    }

    const bool modeSwitched = (!_wasPumpOn || desiredLoop != _activeInnerLoop ||
                               _pumpMode != _prevPumpMode || _manualMode != _prevManualMode);
    if (modeSwitched) {
        _wasPumpOn = true;
        _prevPumpMode = _pumpMode;
        _prevManualMode = _manualMode;
        if (desiredLoop == ActiveInnerLoop::Pressure) {
            configureStockPressurePid(nowMs);
        } else if (desiredLoop == ActiveInnerLoop::Flow) {
            configureStockFlowPid(nowMs);
        } else {
            _pumpPid.reset();
            _activeInnerLoop = ActiveInnerLoop::DirectPower;
        }
    }

    if (desiredLoop == ActiveInnerLoop::Pressure) {
        // Stock 4-stage pressure gain scheduler
        if (_pressureStage == 0) {
            if (_pressureBar >= 0.5f || (targetP > 0.05f && (_pressureBar / targetP) >= 0.7f)) {
                _pressureStage = 1;
                _pumpPid.setTunings(_pidGains[0], _pidGains[1], _pidGains[2]);
            }
        } else if (_pressureStage == 1) {
            if ((nowMs - _pressureStageStartMs) >= 6000 || (targetP > 0.05f && (_pressureBar / targetP) > 0.5f)) {
                _pressureStage = 2;
                _pumpPid.setTunings((_pidGains[0] + _pidGains[3]) * 0.5f,
                                    (_pidGains[1] + _pidGains[4]) * 0.5f,
                                    (_pidGains[2] + _pidGains[5]) * 0.5f);
                _pressureStableStartMs = 0;
            }
        } else if (_pressureStage == 2) {
            if (std::fabs(_pressureBar - targetP) <= 1.0f) {
                if (_pressureStableStartMs == 0) {
                    _pressureStableStartMs = nowMs;
                } else if ((nowMs - _pressureStableStartMs) >= 2000) {
                    _pressureStage = 3;
                    _pumpPid.setTunings(_pidGains[3], _pidGains[4], _pidGains[5]);
                }
            } else {
                _pressureStableStartMs = 0;
            }
        }

        // Crisp downward pressure release when user pulls manual paddle down
        if (manualOverride && _manualMode == ManualControlMode::Pressure) {
            if (targetP < (_lastManualTargetP - 0.25f) && _pressureBar > (targetP + 0.3f)) {
                _pumpPid.setOutputSum(std::min(_pumpPid.outputSum, static_cast<float>(_lastPumpDuty) * 0.5f));
            }
            _lastManualTargetP = targetP;
        }

        // Sliding-mode predictive pressure brake (P_pred = P + tau * dP/dt):
        // Transparent during high-flow coarse/Soup fills (dP/dt ~ 0 -> full 8 ml/s preserved),
        // but pre-emptively bleeds fill-phase integral windup ~0.65s before hitting targetP on dense pucks/blind baskets.
        if (_prevPressRateMs == 0) {
            _prevPressForRate = _pressureBar;
            _prevPressRateMs = nowMs;
            _pressRateBarS = 0.0f;
        } else if ((nowMs - _prevPressRateMs) >= 80u) {
            const float dtS = std::clamp(static_cast<float>(nowMs - _prevPressRateMs) / 1000.0f, 0.05f, 0.5f);
            const float rawRate = std::clamp((_pressureBar - _prevPressForRate) / dtS, -15.0f, 15.0f);
            _pressRateBarS = _pressRateBarS * 0.55f + rawRate * 0.45f;
            _prevPressForRate = _pressureBar;
            _prevPressRateMs = nowMs;
        }
        const float tauS = (_primusModel == PrimusModel::KD360S) ? 0.55f : 0.40f;
        const float leadBar = (_pressRateBarS > 0.55f) ? std::min(_pressRateBarS * tauS, 3.0f) : 0.0f;
        const float pCtrl = _pressureBar + leadBar;
        if (_pressureBar > (targetP + 0.15f) && _pumpPid.outputSum > 0.0f) {
            // Zone 2 (already above target): crisp fast-bleed so pump stops in ~0.2-0.3s instead of dragging
            const float over = _pressureBar - targetP;
            const float bleed = std::min(_pumpPid.outputSum, 0.5f + over * 2.5f);
            _pumpPid.setOutputSum(std::max(0.0f, _pumpPid.outputSum - bleed));
        } else if (leadBar > 0.30f && pCtrl >= targetP && _pumpPid.outputSum > 2.5f) {
            // Zone 1 (still below target, approaching fast): gentle deceleration with 2% floor (never slams to 0%)
            const float excess = pCtrl - targetP;
            const float bleed = std::min(_pumpPid.outputSum * 0.35f, 0.3f + excess * 0.9f);
            _pumpPid.setOutputSum(std::max(2.0f, _pumpPid.outputSum - bleed));
        }

        // Parallel closed-loop flow-cap override (bumpless min-selector):
        // Pressure PID tracks targetP while an independent Flow PID tracks pressureFlowCap using the real flowmeter.
        // Taking min(pressureDuty, flowDuty) with mutual anti-windup eliminates both 15%-floor surges and bang-bang chatter.
        _pumpPid.setOutputLimits(0.0f, 100.0f);
        _pumpPid.compute(targetP, pCtrl, nowMs);
        float duty = std::clamp(_pumpPid.output, 0.0f, 100.0f);

        if (pressureFlowCap > 0.05f) {
            if (!_flowCapPid.getMode()) {
                const uint32_t fSampleMs = _pidTuning.overrideEnabled
                                               ? static_cast<uint32_t>(_pidTuning.flowSampleMs)
                                               : ((_primusModel == PrimusModel::KD360S) ? 250u : 500u);
                const float fMax = getEffectiveFlowMaxDuty();
                const float fKp = _pidTuning.overrideEnabled
                                      ? _pidTuning.flowKp
                                      : ((_primusModel == PrimusModel::KD360S) ? 1.8f : (3.0f * getPumpGainMultiplier()));
                const float fKi = _pidTuning.overrideEnabled
                                      ? _pidTuning.flowKi
                                      : ((_primusModel == PrimusModel::KD360S) ? 2.0f : (3.0f * getPumpGainMultiplier()));
                const float fKd = _pidTuning.overrideEnabled
                                      ? _pidTuning.flowKd
                                      : ((_primusModel == PrimusModel::KD360S) ? 0.35f : (0.15f * getPumpGainMultiplier()));
                _flowCapPid.setSampleTime(fSampleMs);
                _flowCapPid.setOutputLimits(0.0f, fMax);
                _flowCapPid.setTunings(fKp, fKi, fKd);
                _flowCapPid.output = std::clamp(static_cast<float>(_lastPumpDuty), 0.0f, fMax);
                _flowCapPid.setMode(true, _flowMlS, nowMs);
                _flowCapPid.setDeadband(0.1f);
            }
            _flowCapPid.compute(pressureFlowCap, _flowMlS, nowMs);
            const float flowDuty = std::clamp(_flowCapPid.output, 0.0f, 100.0f);
            if (flowDuty < duty) {
                duty = flowDuty;
                _softLimiterActive = true;
                _pumpPid.output = duty;
                if (_pumpPid.outputSum > duty) {
                    _pumpPid.setOutputSum(duty);
                }
            } else {
                _softLimiterActive = false;
                const float trackCap = std::min(100.0f, duty + 4.0f);
                if (_flowCapPid.outputSum > trackCap) {
                    _flowCapPid.setOutputSum(trackCap);
                    _flowCapPid.output = std::min(_flowCapPid.output, trackCap);
                }
            }
        } else {
            _softLimiterActive = false;
            if (_flowCapPid.getMode()) {
                _flowCapPid.reset();
            }
        }

        return static_cast<uint8_t>(std::clamp(duty + 0.5f, 0.0f, 100.0f));
    }

    if (desiredLoop == ActiveInnerLoop::Flow) {
        // Two-stage flow startup matching stock KD360S:
        // Stage 1 (< 0.3 ml/s): cap at 60% + low Ki (<= 0.8) to stop blind-zone integral windup & startup overshoot.
        // Stage 2 (>= 0.3 ml/s): unlock full 100% cap and switch to steady-state flow PID gains.
        const bool ffActive = _flowFf.isEnabled();
        const float flowMax = getEffectiveFlowMaxDuty();
        const float stageMax = _flowPrimed ? flowMax : std::min(flowMax, 60.0f);
        const float outMax = stageMax;
        float flowDuty = 0.0f;

        if (ffActive) {
            // Optional 4-parameter flow feedforward: u_ff = a0 + a1*Q + a2*P + a3*Q*P (all-zero disables -> stock PID)
            const float rawFf = _flowFf.a0 + _flowFf.a1 * targetF + _flowFf.a2 * _pressureBar +
                                _flowFf.a3 * targetF * _pressureBar;
            const float ffBase = std::clamp(0.85f * std::clamp(rawFf, 1.0f, outMax), 1.0f, outMax);

            if (!_flowPrimed) {
                if (_flowMlS >= 0.3f) {
                    _flowPrimed = true;
                    _pumpPid.setTunings(_flowSteadyKp, _flowSteadyKi, _flowSteadyKd);
                    _pumpPid.setOutputLimits(1.0f - ffBase, outMax - ffBase);
                    _pumpPid.output = 0.0f;
                    _pumpPid.setOutputSum(0.0f);
                    _pumpPid.initialize(_flowMlS, nowMs);
                } else {
                    // Dead-time blind zone (< 0.3 ml/s): hold conservative feedforward and freeze PID integrator
                    _pumpPid.output = 0.0f;
                    _pumpPid.setOutputSum(0.0f);
                    _pumpPid.lastTimeMs = nowMs;
                    flowDuty = std::clamp(ffBase, 1.0f, outMax);
                }
            } else if (modeSwitched) {
                // Entering flow mode while already primed (e.g. pressure -> flow limit): seed trim to 0 around ffBase
                _pumpPid.setTunings(_flowSteadyKp, _flowSteadyKi, _flowSteadyKd);
                _pumpPid.setOutputLimits(1.0f - ffBase, outMax - ffBase);
                _pumpPid.output = 0.0f;
                _pumpPid.setOutputSum(0.0f);
                _pumpPid.initialize(_flowMlS, nowMs);
            }

            if (_flowPrimed) {
                _pumpPid.setOutputLimits(1.0f - ffBase, outMax - ffBase);
                _pumpPid.compute(targetF, _flowMlS, nowMs);
                flowDuty = std::clamp(ffBase + _pumpPid.output, 1.0f, outMax);
            }
        } else {
            if (!_flowPrimed && _flowMlS >= 0.3f) {
                _flowPrimed = true;
                _pumpPid.setTunings(_flowSteadyKp, _flowSteadyKi, _flowSteadyKd);
            }
            _pumpPid.setOutputLimits(1.0f, outMax);
            _pumpPid.compute(targetF, _flowMlS, nowMs);
            flowDuty = std::clamp(_pumpPid.output, 0.0f, stageMax);
        }

        // Parallel closed-loop pressure-cap override (bumpless min-selector):
        // Replaces legacy 20%-floored soft limiter so flow phases with a pressure cap (e.g. 5.5 bar) hold pressure cleanly.
        float duty = flowDuty;
        if (flowPressureCap > 0.1f) {
            if (!_pressCapPid.getMode()) {
                updateStockPidGains();
                const uint32_t pSampleMs = _pidTuning.overrideEnabled
                                               ? static_cast<uint32_t>(_pidTuning.pressSampleMs)
                                               : 250u;
                _pressCapPid.setSampleTime(pSampleMs);
                _pressCapPid.setOutputLimits(0.0f, stageMax);
                _pressCapPid.setTunings(_pidGains[0], _pidGains[1], _pidGains[2]);
                _pressCapPid.output = std::clamp(static_cast<float>(_lastPumpDuty), 0.0f, stageMax);
                _pressCapPid.setMode(true, _pressureBar, nowMs);
                _pressCapPid.setDeadband(0.1f);
            }
            _pressCapPid.compute(flowPressureCap, _pressureBar, nowMs);
            const float pressDuty = std::clamp(_pressCapPid.output, 0.0f, stageMax);
            if (pressDuty < duty) {
                duty = pressDuty;
                _softLimiterActive = true;
                if (!ffActive) {
                    _pumpPid.output = duty;
                    if (_pumpPid.outputSum > duty) {
                        _pumpPid.setOutputSum(duty);
                    }
                }
            } else {
                _softLimiterActive = false;
                const float trackCap = std::min(stageMax, duty + 4.0f);
                if (_pressCapPid.outputSum > trackCap) {
                    _pressCapPid.setOutputSum(trackCap);
                    _pressCapPid.output = std::min(_pressCapPid.output, trackCap);
                }
            }
        } else {
            _softLimiterActive = false;
            if (_pressCapPid.getMode()) {
                _pressCapPid.reset();
            }
        }

        return static_cast<uint8_t>(std::clamp(duty + 0.5f, 0.0f, stageMax));
    }

    _softLimiterActive = false;
    // Direct power fallback (open-loop % power)
    float duty = _pumpPower;
    if (_waterFlowLimit && _flowMlS > 3.8f && _manualMode == ManualControlMode::Off) {
        duty = std::min(duty, 45.0f);
    }
    return static_cast<uint8_t>(std::clamp(duty + 0.5f, 0.0f, 100.0f));
}

void PrimusControllerClient::setSteamDispensing(bool active) {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    if (active) {
        if (!_steamBoilerActive) {
            _steamBoilerActive = true;
        }
        if (!_steamDispensing) {
            _steamDispensing = true;
            _steamStartedAt = millis();
            ESP_LOGI("PrimusClient", "Steam dispensing ON (%s, lv=%u, pulse=%u/%ums, target=%.0fC)",
                     getModelName(), _steamPowerLevel, getSteamPulseOnMs(), getSteamPulseOffMs(),
                     getSteamActiveTargetC());
        }
    } else if (_steamDispensing) {
        _steamDispensing = false;
        ESP_LOGI("PrimusClient", "Steam dispensing OFF (%s, idle target=%.0fC)",
                 getModelName(), getSteamIdleTargetC());
    }
}

void PrimusControllerClient::sendTxPacket() {
    std::array<uint8_t, 37> tx{};
    bool shouldLog = false;
    const char *logModel = "KD360X";
    uint8_t logRx[4]{'0', '0', '0', '0'};
    int logPumpMode = 0;
    float logTp = 0.0f, logTf = 0.0f, logP = 0.0f, logF = 0.0f;
    int logPAdc = 0, logPadAdc = 0;
    bool logPadIdle = false;
    uint16_t logWl = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        tx[0] = 'v';
        tx[1] = 0x22; // 34

#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    const bool linkHealthy = _connected;
#else
    const bool linkHealthy = _connected && (_lastRxAt > 0);
#endif
    const bool inStandby = (!_brewBoilerActive && !_steamBoilerActive);
    const bool userPumpOn = !inStandby && linkHealthy && (_pumpPower > 0.5f || _targetPressure > 0.1f || _targetFlow > 0.05f);
    // Clear software dry-run latch on standby or on a fresh user brew/flush start
    if (inStandby) {
        _preheatDone = false;
    }
    if (inStandby || (userPumpOn && !_prevUserPumpOn)) {
        _dryRunTankEmpty = false;
        _dryRunStartMs = 0;
        _tankEmpty = _sensorTankEmpty;
    }
    _prevUserPumpOn = userPumpOn;
    // Boiler fill has exclusive pump priority so user pump commands can never run against a closed brew solenoid
    const bool fillActivelyPumping = _boilerFilling && (_waterLevelAdc < 2500);
    const bool effectivePumpOn = !inStandby && linkHealthy && !_tankEmpty &&
                                 (_boilerFilling ? fillActivelyPumping : userPumpOn);
    const bool brewActive = !inStandby && linkHealthy && (_brewValveOpen || userPumpOn) && !_boilerFilling;
    const bool acErr = (_pbStatus == 3) || ((_pbFaultMask & 0x0001u) != 0);
    const bool steamFault = acErr || (_pbFaultMask & 0x0209u) != 0 || _severeOverheatLatched;
    const bool boilerFault = acErr || (_pbFaultMask & 0x0103u) != 0 || _boilerStallFault || _severeOverheatLatched;
    const bool groupFault = acErr || (_pbFaultMask & 0x0405u) != 0 || _severeOverheatLatched;
    const bool steamActive = !inStandby && linkHealthy && _steamDispensing && _steamBoilerActive && !steamFault && !_tankEmpty;
    const bool hotWaterActive = !inStandby && linkHealthy && _waterValveOpen && !_tankEmpty;
    const bool effectiveHotWater = hotWaterActive && !brewActive && !_boilerFilling;
    const bool anyActive = brewActive || _boilerFilling || steamActive || hotWaterActive;
    // Stock KD360S UART packet layout:
    // tx[2] is the machine state enum (0=power-off/sleep -> forces tx[3]=6 which cuts power!,
    // 1=boot/logo, 2=preheat, 3=ready/running). Never send tx[2]=0 / tx[3]=6 while awake/standby;
    // keep heaters disabled via tx[14..16]='0' and tx[11..13]=0 instead.
#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    tx[2] = _connected ? 3 : 1;
#else
    tx[2] = (_lastRxAt > 0) ? 3 : 1;
#endif

    // Stock mode mapping:
    // 0=idle, 1=steam only, 2=brew only, 3=brew+steam, 4=hotwater/drain, 5=hotwater+steam
    uint8_t mode = 0;
    if (brewActive || _boilerFilling) {
        mode = steamActive ? 3 : 2;
    } else if (hotWaterActive) {
        mode = steamActive ? 5 : 4;
    } else if (steamActive) {
        mode = 1;
    }
    tx[3] = mode;
    tx[4] = 0;

    // Model-specific thermal offset compensation:
    // KD360S: brew boiler fixed +3C (cap 102C), group head fixed +2C (cap 105C).
    // KD360X: brew boiler +4C brew / +6C idle (cap 102C), group +2C brew / +4C idle (cap 105C).
    const bool is360s = (_primusModel == PrimusModel::KD360S);
    const float boilerOffsetC = is360s ? 3.0f : (brewActive ? 4.0f : 6.0f);
    const float groupOffsetC = is360s ? 2.0f : (brewActive ? 2.0f : 4.0f);
    const float boilerTargetComp = _brewBoilerActive
                                       ? std::clamp(_brewTargetC + boilerOffsetC, 0.0f, 102.0f)
                                       : 0.0f;
    const float groupTargetComp = _brewBoilerActive
                                      ? std::clamp(_brewTargetC + groupOffsetC, 0.0f, 105.0f)
                                      : 0.0f;
    const float effSteamTarget = getEffectiveSteamTargetC(brewActive);
    tx[5] = static_cast<uint8_t>(boilerTargetComp);
    tx[6] = static_cast<uint8_t>(groupTargetComp);
    tx[7] = static_cast<uint8_t>(std::clamp(effSteamTarget, 0.0f, STEAM_MAX_SAFE_C));

    tx[8] = _boilerTempC;
    tx[9] = _groupTempC;
    tx[10] = _steamTempC;

    // Sensor sanity: require linkHealthy and valid NTC reading (>= 5C) so an open/zero NTC can never dry-fire heaters.
    const bool boilerHeaterAllowed =
        linkHealthy && _brewBoilerActive && _boilerFilled && !_boilerFilling && !_tankEmpty && !boilerFault && _boilerTempC >= 5;
    const bool groupHeaterAllowed = linkHealthy && _brewBoilerActive && !_tankEmpty && !groupFault && _groupTempC >= 5;
    const bool steamHeaterAllowed = linkHealthy && _steamBoilerActive && !_tankEmpty && !steamFault && _steamTempC >= 5 &&
                                    static_cast<float>(_steamTempC) < STEAM_MAX_SAFE_C;

    const uint32_t now = millis();
    auto stepHeaterPid = [&](StockPrimusPid &pid, bool en, float target, float actual, float maxSafe) -> uint8_t {
        if (!en || target <= 0.0f || actual >= maxSafe) {
            if (pid.getMode()) {
                pid.setMode(false, actual, now);
                pid.output = 0.0f;
                pid.outputSum = 0.0f;
            }
            return 0;
        }
        if (!pid.getMode()) {
            pid.setMode(true, actual, now);
            pid.setDeadband(0.0f);
        }
        pid.compute(target, actual, now);
        return static_cast<uint8_t>(std::clamp(pid.output + 0.5f, 0.0f, 100.0f));
    };
    tx[11] = stepHeaterPid(_boilerTempPid, boilerHeaterAllowed, boilerTargetComp, static_cast<float>(_boilerTempC), 102.0f);
    if (boilerHeaterAllowed && brewActive && _flowMlS > 0.2f && _thermalPid.boilerFf > 0.0f &&
        static_cast<float>(_boilerTempC) <= boilerTargetComp) {
        const float ffBoost = std::clamp(_flowMlS * _thermalPid.boilerFf, 0.0f, 100.0f);
        tx[11] = static_cast<uint8_t>(std::clamp(static_cast<float>(tx[11]) + ffBoost, 0.0f, 100.0f));
    }
    tx[12] = stepHeaterPid(_groupTempPid, groupHeaterAllowed, groupTargetComp, static_cast<float>(_groupTempC), 105.0f);
    if (groupHeaterAllowed && brewActive && _flowMlS > 0.2f && _thermalPid.groupFf > 0.0f &&
        static_cast<float>(_groupTempC) <= groupTargetComp) {
        const float groupFf = std::clamp(_flowMlS * _thermalPid.groupFf, 0.0f, 100.0f);
        tx[12] = static_cast<uint8_t>(std::clamp(static_cast<float>(tx[12]) + groupFf, 0.0f, 100.0f));
    }
    tx[13] = stepHeaterPid(_steamTempPid, steamHeaterAllowed, effSteamTarget, static_cast<float>(_steamTempC), STEAM_MAX_SAFE_C);

    // KD360S 3-heater SSR control:
    // - 7000 ms (0x1b58) time-proportioning SSR window during steady-state temperature holding
    // - Idle preheat: boiler full-ON when >3C below setpoint
    // - Brew-time direct full power: boiler ON whenever < setpoint, group head ON whenever < setpoint-1C
    // - Brew-time steam power yield: pause steam heater above 100C while brewing so AC power prioritizes brew stability
    // - Steam dispensing direct full power: steam heater ON full power while steaming
    // - Hard safety caps preserved on all 3 channels: boiler <102C, group <105C, steam <STEAM_MAX_SAFE_C, NTC <213C
    const uint32_t pwmPhaseMs = now % 7000u;                    // 0..6999 ms within stock 7s SSR window
    const uint32_t pwmPhasePct = (pwmPhaseMs * 100u) / 7000u;   // 0..99%
    const float boilerT = static_cast<float>(_boilerTempC);
    const float groupT = static_cast<float>(_groupTempC);
    const float steamT = static_cast<float>(_steamTempC);

    bool boilerHeaterOn = false;
    if (boilerHeaterAllowed && _boilerTempC < 102 && _boilerTempC < 213) {
        if (brewActive) {
            if (!is360s && _thermalPid.boilerFf <= 0.0f) {
                // Stock KD360X flow-stepped brew feedforward in 7000ms SSR window:
                // <target-2C: 100%; <=target+1C: 10% (<1.5), 20% (<2.0), 60% (<4.0), 80% (<6.0), 100% (>=6.0 ml/s)
                if (boilerT < (boilerTargetComp - 2.0f)) {
                    boilerHeaterOn = true;
                } else if (boilerT <= (boilerTargetComp + 1.0f)) {
                    if (_flowMlS < 1.5f) {
                        boilerHeaterOn = (pwmPhaseMs < 700u);
                    } else if (_flowMlS < 2.0f) {
                        boilerHeaterOn = (pwmPhaseMs < 1400u);
                    } else if (_flowMlS < 4.0f) {
                        boilerHeaterOn = (pwmPhaseMs < 4200u);
                    } else if (_flowMlS < 6.0f) {
                        boilerHeaterOn = (pwmPhaseMs < 5600u);
                    } else {
                        boilerHeaterOn = true;
                    }
                }
            } else {
                // Stock KD360S (or user-configured boilerFf): bypass slow PID window during brew to prevent temp droop
                const bool allowEq = (_flowMlS > 0.2f && _thermalPid.boilerFf > 0.0f);
                boilerHeaterOn = allowEq ? (boilerT <= boilerTargetComp) : (boilerT < boilerTargetComp);
            }
        } else if (boilerT < (boilerTargetComp - 3.0f)) {
            // Stock: full-power rapid preheat when >3C below setpoint
            boilerHeaterOn = true;
        } else if (boilerT < boilerTargetComp) {
            boilerHeaterOn = (tx[11] > 0 && pwmPhasePct < tx[11]);
        }
    }

    bool groupHeaterOn = false;
    if (groupHeaterAllowed && _groupTempC < 105 && _groupTempC < 213) {
        if (brewActive && groupT < (groupTargetComp - 1.0f)) {
            // Stockd..6: direct full power during brew when >1C below setpoint
            groupHeaterOn = true;
        } else if (groupT < groupTargetComp || (brewActive && _flowMlS > 0.2f && _thermalPid.groupFf > 0.0f && groupT <= groupTargetComp)) {
            groupHeaterOn = (tx[12] > 0 && pwmPhasePct < tx[12]);
        }
    }

    if (!is360s) {
        if (steamActive && !_prevSteamActive) {
            _kd360xSteamActiveSinceMs = now;
            _kd360xSteamPostRecovery = false;
        } else if (!steamActive && _prevSteamActive) {
            _kd360xSteamActiveSinceMs = 0;
            _kd360xSteamPostRecovery = (steamT < 175.0f);
        } else if (inStandby || !steamHeaterAllowed) {
            _kd360xSteamActiveSinceMs = 0;
            _kd360xSteamPostRecovery = false;
        }
    }
    _prevSteamActive = steamActive;

    bool steamHeaterOn = false;
    if (steamHeaterAllowed && steamT < STEAM_MAX_SAFE_C && _steamTempC < 213) {
        if (!is360s) {
            // Stock KD360X steam thermoblock control:
            // - Active steaming: full ON < target; after 36s continuous steaming at >=190C, 1s pulse throttle
            // - Post-steam recovery (<175C): gentle 20% (1400/7000ms) warm-up until 175C to prevent dry overshoot
            // - Brewing without steam: yield AC wattage above 100C
            // - Idle preheat: full ON below 0.6 * target, 7s SSR PID above 0.6 * target
            if (steamActive) {
                const float steamCap = brewActive ? std::min(effSteamTarget, 190.0f) : effSteamTarget;
                const bool longSteam = (_kd360xSteamActiveSinceMs > 0) && ((now - _kd360xSteamActiveSinceMs) >= 36000u);
                if (steamT >= steamCap) {
                    steamHeaterOn = false;
                } else if (longSteam && steamT >= 190.0f) {
                    steamHeaterOn = (((now - _kd360xSteamActiveSinceMs) / 1000u) % 2u) == 0u;
                } else {
                    steamHeaterOn = true;
                }
            } else if (brewActive && _steamTempC > 100) {
                steamHeaterOn = false;
            } else if (_kd360xSteamPostRecovery) {
                if (steamT < 175.0f) {
                    steamHeaterOn = (pwmPhaseMs < 1400u);
                } else {
                    _kd360xSteamPostRecovery = false;
                }
            } else if (steamT < (effSteamTarget * 0.6f)) {
                steamHeaterOn = true;
            } else if (steamT < effSteamTarget) {
                steamHeaterOn = (tx[13] > 0 && pwmPhasePct < tx[13]);
            }
        } else {
            // Stock KD360S steam/hot-water thermoblock control:
            // - Hot water or steam dispensing: direct full power (< target; capped at 190C during simultaneous brew+steam)
            // - Brewing and not steaming: yield AC wattage above 100C for ALL flow rates (supports high-flow Rao Allonge)
            // - Idle preheat: full ON below 0.9 * target, 7s SSR PID above 0.9 * target
            if (effectiveHotWater) {
                steamHeaterOn = (steamT < effSteamTarget);
            } else if (steamActive) {
                const float steamCap = brewActive ? std::min(effSteamTarget, 190.0f) : effSteamTarget;
                steamHeaterOn = (steamT < steamCap);
            } else if (brewActive && _steamTempC > 100) {
                steamHeaterOn = false;
            } else if (steamT < (effSteamTarget * 0.9f)) {
                steamHeaterOn = true;
            } else if (steamT < effSteamTarget) {
                steamHeaterOn = (tx[13] > 0 && pwmPhasePct < tx[13]);
            }
        }
    }

    if (updateSafetyMonitors(now, linkHealthy, brewActive, boilerHeaterOn, boilerTargetComp)) {
        _pendingCb.errorPending = true;
        _pendingCb.errorCode = ERROR_CODE_RUNAWAY;
    }
    if (_severeOverheatLatched) {
        boilerHeaterOn = false;
        groupHeaterOn = false;
        steamHeaterOn = false;
    }
    if (_boilerStallFault) {
        boilerHeaterOn = false;
    }

    tx[14] = boilerHeaterOn ? '1' : '0';
    tx[15] = groupHeaterOn ? '1' : '0';
    tx[16] = steamHeaterOn ? '1' : '0';

    // KD360S UART TX packet format:
    // tx[17] = Brew group solenoid ('1' for brew or active boiler fill ONLY while waterLevelAdc < 2500)
    // tx[18] = Hot-water outlet solenoid ('1' for hot water, '0' for brew)
    // tx[19] = Steam solenoid ('1' for steam dispensing, '0' otherwise)
    // Note: Main pump speed is controlled by tx[22]=2/3, tx[23..24]=4800, tx[33]=duty%.
    tx[17] = (brewActive || fillActivelyPumping) ? '1' : '0';
    tx[18] = effectiveHotWater ? '1' : '0';
    tx[19] = steamActive ? '1' : '0';

    // Track stock KD360S preheat-complete state
    if (!inStandby && _brewBoilerActive && boilerTargetComp > 0.0f && boilerT >= (boilerTargetComp - 2.0f)) {
        _preheatDone = true;
    }

    // Model-specific TX[20..21] solenoid flags:
    // - KD360S: synchronized '00'/'11', forced '00' in standby/fill/drain/overheat;
    // when full & operating: '11' if (!preheatDone) || (tx[14]=='1' && tx[16]=='0') || (hotWater && tx[16]=='0' && B<=99C).
    // - KD360X: tx[20]='1' when any solenoid active, tx[21]='0'.
    if (_primusModel == PrimusModel::KD360S) {
        const bool kd360sAux = !inStandby && linkHealthy && _boilerFilled && !_boilerFilling && !_severeOverheatLatched &&
                               (!_preheatDone ||
                                (tx[14] == '1' && tx[16] == '0') ||
                                (effectiveHotWater && tx[16] == '0' && _boilerTempC <= 99));
        tx[20] = kd360sAux ? '1' : '0';
        tx[21] = kd360sAux ? '1' : '0';
    } else {
        const bool anyActuator = (tx[17] == '1' || tx[18] == '1' || tx[19] == '1');
        tx[20] = anyActuator ? '1' : '0';
        tx[21] = '0';
    }

    const bool kd360xHotWaterPump = !is360s && effectiveHotWater;
    if (!effectivePumpOn && !kd360xHotWaterPump) {
        tx[22] = 0;
        tx[23] = 0;
        tx[24] = 0;
        tx[33] = 0;
        _lastPumpDuty = 0;
        resetPumpPid(); // Truly reset PID integrator on any safety lockout (tank empty / link lost)
    } else if (fillActivelyPumping) {
        // Stock KD360S/KD360X: 50% soft-start for first 1.5s (fillTimer > 1140), then 100%
        const uint8_t fillDuty = (_boilerFillActiveMs < 1500u) ? 50 : 100;
        tx[22] = 3;
        tx[23] = 0xC0; // 4800 (0x12C0) u16_le pump period required by power board
        tx[24] = 0x12;
        _lastPumpDuty = fillDuty;
        tx[33] = fillDuty;
        resetPumpPid();
    } else if (kd360xHotWaterPump) {
        // Stock KD360X (gear pump): hot water uses main pump (TX[22]=2, TX[23..24]=4800, TX[33]=0xAA/170)
        tx[22] = 2;
        tx[23] = 0xC0;
        tx[24] = 0x12;
        _lastPumpDuty = 170;
        tx[33] = 170;
        resetPumpPid();
    } else {
        const bool isFlowLoop = (_manualMode == ManualControlMode::Flow ||
                                 _manualMode == ManualControlMode::ConstFlow ||
                                 (_manualMode == ManualControlMode::Off && _pumpMode == PumpControlMode::Flow));
        // Stock KD360X always uses TX[22]=3 (0..100% scale) for normal brewing; KD360S uses 2 (pressure) / 3 (flow)
        tx[22] = (!is360s || isFlowLoop) ? 3 : 2;
        tx[23] = 0xC0; // 4800 (0x12C0) u16_le pump period required by power board
        tx[24] = 0x12;
        _lastPumpDuty = computePumpDuty(now);
        tx[33] = _lastPumpDuty;
    }

    // Independent steam thermoblock pulse pump timing:
    // tx[27..28] = u16_le ON ms (70ms for 50Hz 3C/DE/RU, 90ms for 60Hz KR; 4800ms for KD360S continuous hot water)
    // tx[29..30] = u16_le OFF ms (900..300ms for steam levels 1..7, 0 for KD360S continuous hot water)
    // KD360X hot water is driven by the main gear pump above, so its aux pump stays OFF unless steaming.
    uint16_t auxOnMs = 0;
    uint16_t auxOffMs = 0;
    if (steamActive) {
        auxOnMs = getSteamPulseOnMs();
        auxOffMs = getSteamPulseOffMs();
    } else if (effectiveHotWater && is360s) {
        auxOnMs = 4800;
        auxOffMs = 0;
    }
    tx[27] = static_cast<uint8_t>(auxOnMs & 0xFF);
    tx[28] = static_cast<uint8_t>((auxOnMs >> 8) & 0xFF);
    tx[29] = static_cast<uint8_t>(auxOffMs & 0xFF);
    tx[30] = static_cast<uint8_t>((auxOffMs >> 8) & 0xFF);

    tx[31] = static_cast<uint8_t>(_flowPulses & 0xFF);
    tx[32] = static_cast<uint8_t>((_flowPulses >> 8) & 0xFF);
    tx[34] = _pbEcho23;

    uint8_t sum = 0;
    for (size_t i = 0; i < 35; ++i) {
        sum += tx[i];
    }
    tx[35] = sum;
    tx[36] = static_cast<uint8_t>(sum ^ 0xFF);

    // Record lightweight 250ms last-shot telemetry (including pumpDuty%) into static 5KB buffer
    if (userPumpOn && !_boilerFilling) {
        if (!_shotRecActive) {
            _shotRecActive = true;
            _shotRecCount = 0;
            _shotRecStartMs = now;
            _shotRecLastMs = 0;
        }
        if (_shotRecCount < MAX_SHOT_SAMPLES && (_shotRecCount == 0 || (now - _shotRecLastMs) >= 250u)) {
            _shotRecLastMs = now;
            auto &rec = _shotRecBuf[_shotRecCount++];
            rec.tMs = now - _shotRecStartMs;
            rec.pressureCenti = static_cast<uint16_t>(std::clamp(_pressureBar, 0.0f, 20.0f) * 100.0f + 0.5f);
            rec.flowCenti = static_cast<uint16_t>(std::clamp(_flowMlS, 0.0f, 25.0f) * 100.0f + 0.5f);
            rec.targetPressureCenti = static_cast<uint16_t>(std::clamp(_targetPressure, 0.0f, 20.0f) * 100.0f + 0.5f);
            rec.targetFlowCenti = static_cast<uint16_t>(std::clamp(_targetFlow, 0.0f, 25.0f) * 100.0f + 0.5f);
            rec.pumpDuty = _lastPumpDuty;
            rec.boilerTempC = _boilerTempC;
        }
    } else if (_shotRecActive) {
        _shotRecActive = false;
    }

    const bool changed = (tx != _lastTx);
    _lastTx = tx;
    if ((changed && (now - _lastLogAt) >= 500u) || (now - _lastLogAt) >= 2000u) {
        _lastLogAt = now;
        shouldLog = true;
        logModel = getModelName();
        memcpy(logRx, _rxRaw19_22, sizeof(logRx));
        logPumpMode = static_cast<int>(_pumpMode);
        logTp = _targetPressure;
        logTf = _targetFlow;
        logP = _pressureBar;
        logPAdc = _lastRawPressureAdc;
        logF = _flowMlS;
        logPadAdc = _lastRawPaddleAdc;
        logPadIdle = _paddleIdleSeen;
        logWl = _waterLevelAdc;
    }
    } // unlock _stateMutex BEFORE UART write & logging

#ifndef GAGGIMATE_SIM
    if (_uartPort) {
        _uartPort->write(tx.data(), tx.size());
    }
#endif
    if (shouldLog) {
        ESP_LOGI("PrimusClient",
                 "[PRIMUS_TX][%s] st=%u mode=%u brewT=%u/%u steamT=%u/%u hpid=%u/%u/%u hSSR=%c%c%c aux20=%c%c rx19=%c%c%c%c pump=%c(%u%% pm=%d tp=%.1f tf=%.1f) P=%.1f(adc=%d) F=%.2f brewV=%c auxV=%c pad=%d(idle=%d) wl=%u csum=%02X/%02X",
                 logModel, tx[2], tx[3], tx[5], tx[8], tx[7], tx[10], tx[11], tx[12], tx[13], tx[14], tx[15], tx[16],
                 tx[20], tx[21], logRx[0], logRx[1], logRx[2], logRx[3], tx[17], tx[33],
                 logPumpMode, logTp, logTf, logP, logPAdc, logF,
                 tx[18], tx[19], logPadAdc, logPadIdle ? 1 : 0, logWl, tx[35], tx[36]);
    }
}

#ifdef GAGGIMATE_SIM
gm::Payload PrimusControllerClient::buildPing() {
    gm::Payload p{};
    p.type = gm::Payload::Ping;
    return p;
}

gm::Payload PrimusControllerClient::buildBoilerControl(uint8_t index, BoilerControlMode mode, float setpoint) {
    gm::Payload p{};
    p.type = gm::Payload::Boiler;
    p.boiler = {index, mode, setpoint};
    return p;
}

gm::Payload PrimusControllerClient::buildPumpControl(uint8_t index, PumpControlMode mode, float power, float pressure, float flow) {
    gm::Payload p{};
    p.type = gm::Payload::Pump;
    p.pump = {index, mode, power, pressure, flow};
    return p;
}

gm::Payload PrimusControllerClient::buildRelayControl(uint8_t index, bool open) {
    gm::Payload p{};
    p.type = gm::Payload::Relay;
    p.relay = {index, open};
    return p;
}

gm::Payload PrimusControllerClient::buildHeaterSettings(float, float, float, float, bool, uint32_t, float, float, float) {
    return gm::Payload{};
}

gm::Payload PrimusControllerClient::buildPumpSettings(float, float, float, float, float, float, float, float, float, float, float,
                                                      float, float) {
    return gm::Payload{};
}

gm::Payload PrimusControllerClient::buildAutotune(uint32_t, uint32_t, uint32_t) {
    return gm::Payload{};
}

gm::Payload PrimusControllerClient::buildPressureScale(float scale) {
    _pressureScale = scale;
    return gm::Payload{};
}

gm::Payload PrimusControllerClient::buildScaleFactors(float, float, uint16_t, float, float) {
    return gm::Payload{};
}

gm::Payload PrimusControllerClient::buildTare() { return gm::Payload{}; }
gm::Payload PrimusControllerClient::buildHardwareScaleTare() { return gm::Payload{}; }
gm::Payload PrimusControllerClient::buildLedControl(const LedChannelCommand *, size_t) { return gm::Payload{}; }
#else
gm::Payload PrimusControllerClient::buildPing() {
    gm::Payload p = gaggimate_Payload_init_zero;
    p.which_content = gaggimate_Payload_ping_tag;
    return p;
}

gm::Payload PrimusControllerClient::buildBoilerControl(uint8_t index, BoilerControlMode mode, float setpoint) {
    gm::Payload p = gaggimate_Payload_init_zero;
    p.which_content = gaggimate_Payload_boiler_tag;
    p.content.boiler.index = index;
    p.content.boiler.mode = static_cast<gm::BoilerMode>(mode);
    p.content.boiler.setpoint = setpoint;
    return p;
}

gm::Payload PrimusControllerClient::buildPumpControl(uint8_t index, PumpControlMode mode, float power, float pressure, float flow) {
    gm::Payload p = gaggimate_Payload_init_zero;
    p.which_content = gaggimate_Payload_pump_tag;
    p.content.pump.index = index;
    p.content.pump.mode = static_cast<gm::PumpMode>(mode);
    p.content.pump.power = power;
    p.content.pump.pressure = pressure;
    p.content.pump.flow = flow;
    return p;
}

gm::Payload PrimusControllerClient::buildRelayControl(uint8_t index, bool open) {
    gm::Payload p = gaggimate_Payload_init_zero;
    p.which_content = gaggimate_Payload_relay_tag;
    p.content.relay.index = index;
    p.content.relay.open = open;
    return p;
}

gm::Payload PrimusControllerClient::buildHeaterSettings(float, float, float, float, bool, uint32_t, float, float, float) {
    return gaggimate_Payload_init_zero;
}

gm::Payload PrimusControllerClient::buildPumpSettings(float, float, float, float, float, float, float, float, float, float, float,
                                                      float, float) {
    return gaggimate_Payload_init_zero;
}

gm::Payload PrimusControllerClient::buildAutotune(uint32_t, uint32_t, uint32_t) {
    return gaggimate_Payload_init_zero;
}

gm::Payload PrimusControllerClient::buildPressureScale(float scale) {
    _pressureScale = scale;
    return gaggimate_Payload_init_zero;
}

gm::Payload PrimusControllerClient::buildScaleFactors(float, float, uint16_t, float, float) {
    return gaggimate_Payload_init_zero;
}

gm::Payload PrimusControllerClient::buildTare() {
    _shotWaterMl = 0.0f;
    return gaggimate_Payload_init_zero;
}
gm::Payload PrimusControllerClient::buildHardwareScaleTare() { return gaggimate_Payload_init_zero; }
gm::Payload PrimusControllerClient::buildLedControl(const LedChannelCommand *, size_t) { return gaggimate_Payload_init_zero; }
#endif

void PrimusControllerClient::sendBoilerControl(uint8_t index, BoilerControlMode, float setpoint) {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    const bool en = (setpoint > 0.0f);
    if (index == 0) {
        _brewBoilerActive = en;
        if (en) {
            _brewTargetC = setpoint;
        }
    } else if (index == 1) {
        _steamBoilerActive = en;
        if (!en) {
            _steamDispensing = false;
        } else {
            _steamTargetC = getSteamIdleTargetC();
        }
    }
}

void PrimusControllerClient::sendPumpControl(uint8_t, PumpControlMode mode, float power, float pressure, float flow) {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    _pumpMode = mode;
    _pumpPower = power;
    _targetPressure = pressure;
    _targetFlow = flow;
}

void PrimusControllerClient::sendRelayControl(uint8_t index, bool open) {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    if (index == 0) {
        _brewValveOpen = open;
    } else if (index == 1) {
        _altRelayOpen = open;
    } else if (index == 2) {
        _refillRelayOpen = open;
    } else if (index == 3) {
        _waterValveOpen = open;
    }
}

void PrimusControllerClient::sendMachineHardware(const gm::MachineHardwareSettings &settings) {
    if (_machineHardwareCb) {
        _machineHardwareCb(machineHardwareHash(settings), true, false);
    }
}

void PrimusControllerClient::send(const gm::Payload &payload) {
#ifdef GAGGIMATE_SIM
    switch (payload.type) {
    case gm::Payload::Boiler:
        sendBoilerControl(payload.boiler.index, payload.boiler.mode, payload.boiler.setpoint);
        break;
    case gm::Payload::Pump:
        sendPumpControl(payload.pump.index, payload.pump.mode, payload.pump.power, payload.pump.pressure, payload.pump.flow);
        break;
    case gm::Payload::Relay:
        sendRelayControl(payload.relay.index, payload.relay.open);
        break;
    default:
        break;
    }
#else
    switch (payload.which_content) {
    case gaggimate_Payload_boiler_tag:
        sendBoilerControl(payload.content.boiler.index,
                          static_cast<BoilerControlMode>(payload.content.boiler.mode),
                          payload.content.boiler.setpoint);
        break;
    case gaggimate_Payload_pump_tag:
        sendPumpControl(payload.content.pump.index,
                        static_cast<PumpControlMode>(payload.content.pump.mode),
                        payload.content.pump.power,
                        payload.content.pump.pressure,
                        payload.content.pump.flow);
        break;
    case gaggimate_Payload_relay_tag:
        sendRelayControl(payload.content.relay.index, payload.content.relay.open);
        break;
    default:
        break;
    }
#endif
}

void PrimusControllerClient::sendBatch(const gm::Payload *payloads, size_t count) {
    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
    for (size_t i = 0; i < count; ++i) {
        send(payloads[i]);
    }
}
