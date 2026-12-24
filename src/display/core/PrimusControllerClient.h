#ifndef PRIMUS_CONTROLLER_CLIENT_H
#define PRIMUS_CONTROLLER_CLIENT_H

#include "GaggiMateClient.h"
#include <Arduino.h>
#include <algorithm>
#include <array>
#include <functional>
#include <mutex>
#include <vector>

// Drop-in replacement for GaggiMateClient that speaks the WPM Primus (KD360X/KD360S)
// 19200-baud Serial1 protocol (28-byte 'g' RX / 37-byte 'v' TX) and reads local
// GPIO4 (paddle) and GPIO19 (pressure transducer) ADCs.
class PrimusControllerClient {
  public:
    using ConnectionCallback = GaggiMateClient::ConnectionCallback;
    using IncompatibleCallback = GaggiMateClient::IncompatibleCallback;
    using SystemInfoCallback = GaggiMateClient::SystemInfoCallback;
    using SensorCallback = GaggiMateClient::SensorCallback;
    using ButtonCallback = GaggiMateClient::ButtonCallback;
    using AutotuneResultCallback = GaggiMateClient::AutotuneResultCallback;
    using VolumetricCallback = GaggiMateClient::VolumetricCallback;
    using ScaleCallback = GaggiMateClient::ScaleCallback;
    using SteamLevelCallback = GaggiMateClient::SteamLevelCallback;
    using TankLevelCallback = GaggiMateClient::TankLevelCallback;
    using MachineHardwareCallback = GaggiMateClient::MachineHardwareCallback;
    using TofCallback = GaggiMateClient::TofCallback;
    using ErrorCallback = GaggiMateClient::ErrorCallback;

    PrimusControllerClient() = default;

#ifdef GAGGIMATE_SIM
    void enableUart(uint8_t rxPin, uint8_t txPin, HardwareSerial &port = Serial, uint32_t baud = 19200);
#else
    void enableUart(uint8_t rxPin, uint8_t txPin, HardwareSerial &port = Serial1, uint32_t baud = 19200);
#endif
    void init(const String &deviceName);
    void loop();
#if !defined(GAGGIMATE_SIM)
    void startEarlyKeepalive(uint8_t rxPin, uint8_t txPin);
    void stopEarlyKeepalive();
#endif

    bool isReadyForConnection() const { return false; }
    bool connectToServer() { return true; }
    bool isConnected() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _connected;
    }
    void disconnect() {}

    LinkType getLinkType() const { return LinkType::Uart; }
    int getRssi() const { return 0; }
    OtaSender *getOtaSender() { return nullptr; }
    void clearBonds() {}

    uint32_t getLatencyMs() const { return 5; }
    uint32_t getLastLatencyMs() const { return 5; }
    bool hasLatency() const { return _connected; }
    uint32_t getRetransmits() const { return 0; }
    bool isIdle() const { return true; }
    void setLowLatency(bool) {}

    // Payload builders (mirroring GaggiMateClient)
    gm::Payload buildPing();
    gm::Payload buildBoilerControl(uint8_t index, BoilerControlMode mode, float setpoint);
    gm::Payload buildPumpControl(uint8_t index, PumpControlMode mode, float power, float pressure, float flow);
    gm::Payload buildRelayControl(uint8_t index, bool open);
    gm::Payload buildHeaterSettings(float kp, float ki, float kd, float kf, bool heaterCoordinationEnabled, uint32_t handoverMs,
                                    float steamKp, float steamKi, float steamKd);
    gm::Payload buildPumpSettings(float a, float b, float c, float d, float commutationGain, float convergenceGain,
                                  float integralGain, float maxPower, float slipA, float slipB, float slipC, float slipD,
                                  float minPower = 0.0f);
    gm::Payload buildAutotune(uint32_t testTime, uint32_t samples, uint32_t heaterWattage);
    gm::Payload buildPressureScale(float scale);
    gm::Payload buildScaleFactors(float scaleFactor1, float scaleFactor2, uint16_t sampleRateSps = 10,
                                  float idleFilterAlpha = 0.80f, float activeFilterAlpha = 0.80f);
    gm::Payload buildTare();
    gm::Payload buildHardwareScaleTare();
    gm::Payload buildLedControl(const LedChannelCommand *channels, size_t count);

    // Direct commands
    void sendPing() {}
    void sendBoilerControl(uint8_t index, BoilerControlMode mode, float setpoint);
    void sendPumpControl(uint8_t index, PumpControlMode mode, float power, float pressure, float flow);
    void sendRelayControl(uint8_t index, bool open);
    void sendHeaterSettings(float, float, float, float, bool, uint32_t, float, float, float) {}
    void sendPumpSettings(float, float, float, float, float, float, float, float, float, float, float, float, float = 0.0f) {}
    void sendAutotune(uint32_t, uint32_t, uint32_t) {}
    void sendPressureScale(float scale) { _pressureScale = scale; }
    void sendScaleFactors(float, float, uint16_t = 10, float = 0.80f, float = 0.80f) {}
    void tare() {}
    void tareHardwareScale() {}
    void sendLedControl(const LedChannelCommand *, size_t) {}
    void sendMachineHardware(const gm::MachineHardwareSettings &);

    void send(const gm::Payload &payload);
    void sendBatch(const gm::Payload *payloads, size_t count);

    void onIncompatibleController(IncompatibleCallback cb) { _incompatibleCb = std::move(cb); }
    void onConnectionChanged(ConnectionCallback cb) { _connCb = std::move(cb); }
    void onSendFailed(std::function<void()> cb) { _sendFailedCb = std::move(cb); }
    void onSystemInfo(SystemInfoCallback cb) { _systemInfoCb = std::move(cb); }
    void onSensorData(SensorCallback cb) { _sensorCb = std::move(cb); }
    void onButtonState(ButtonCallback cb) { _buttonCb = std::move(cb); }
#ifdef GAGGIMATE_SIM
    void simulateButton(uint8_t index, bool pressed) {
        if (_buttonCb)
            _buttonCb(index, pressed);
    }
#endif
    void onAutotuneResult(AutotuneResultCallback cb) { _autotuneResultCb = std::move(cb); }
    void onVolumetricMeasurement(VolumetricCallback cb) { _volumetricCb = std::move(cb); }
    void onScaleMeasurement(ScaleCallback cb) { _scaleCb = std::move(cb); }
    void onSteamLevel(SteamLevelCallback cb) { _steamLevelCb = std::move(cb); }
    void onTankLevel(TankLevelCallback cb) { _tankLevelCb = std::move(cb); }
    void onMachineHardware(MachineHardwareCallback cb) { _machineHardwareCb = std::move(cb); }
    void onTofMeasurement(TofCallback cb) { _tofCb = std::move(cb); }
    void onError(ErrorCallback cb) { _errorCb = std::move(cb); }

    std::array<uint8_t, 37> getLastTxPacket() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _lastTx;
    }

    struct PrimusShotSample {
        uint32_t tMs;
        uint16_t pressureCenti;
        uint16_t flowCenti;
        uint16_t targetPressureCenti;
        uint16_t targetFlowCenti;
        uint8_t pumpDuty;
        uint8_t boilerTempC;
    };
    static constexpr size_t MAX_SHOT_SAMPLES = 360; // 90s @ 250ms = 5040 bytes static RAM

    size_t getLastShotSampleCount() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _shotRecCount;
    }
    size_t copyLastShotSamples(PrimusShotSample *dst, size_t maxCount) const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        const size_t n = std::min(_shotRecCount, maxCount);
        if (dst && n > 0) {
            memcpy(dst, _shotRecBuf, n * sizeof(PrimusShotSample));
        }
        return n;
    }

    enum class ManualControlMode : uint8_t {
        Off = 0,
        Pressure,
        Flow,
        ConstPressure,
        ConstFlow,
    };

    // Primus-specific machine settings (KD360X & KD360S)
    // KD360X steam thermoblock: 175C idle ready, 200C active dispensing, 70ms ON / 900..300ms OFF.
    // KD360S steam thermoblock: 160C (lv1-5) / 175C (lv6-7) idle, 150C while brewing, 190C active, 90ms ON / 900..300ms OFF.
    static constexpr uint8_t STEAM_LEVEL_MIN = 1;
    static constexpr uint8_t STEAM_LEVEL_MAX = 7;
    static constexpr float STEAM_IDLE_TARGET_C = 175.0f;
    static constexpr float STEAM_ACTIVE_TARGET_C = 200.0f;
    static constexpr float STEAM_MAX_SAFE_C = 213.0f;
    static constexpr uint32_t STEAM_MAX_DURATION_MS = 120000;

    void setSteamPowerLevel(uint8_t level) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _steamPowerLevel = (level < STEAM_LEVEL_MIN) ? STEAM_LEVEL_MIN : (level > STEAM_LEVEL_MAX ? STEAM_LEVEL_MAX : level);
    }
    uint8_t getSteamPowerLevel() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _steamPowerLevel;
    }
    uint16_t getSteamPulseOnMs() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _steamPulseOnMs;
    }
    uint16_t getSteamPulseOffMs() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        static constexpr uint16_t kOffMs[STEAM_LEVEL_MAX] = {900, 800, 700, 600, 500, 400, 300};
        return kOffMs[_steamPowerLevel - 1];
    }
    float getSteamIdleTargetC() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_primusModel == PrimusModel::KD360S) {
            return (_steamPowerLevel >= 6) ? 175.0f : 160.0f;
        }
        return STEAM_IDLE_TARGET_C;
    }
    float getSteamActiveTargetC() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return (_primusModel == PrimusModel::KD360S) ? 190.0f : STEAM_ACTIVE_TARGET_C;
    }
    void setSteamDispensing(bool active);
    void toggleSteamDispensing() { setSteamDispensing(!isSteamDispensing()); }
    bool isSteamDispensing() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _steamDispensing;
    }
    float getEffectiveSteamTargetC(bool brewing = false) const {
        if (!_steamBoilerActive) {
            return 0.0f;
        }
        if (_steamDispensing) {
            return getSteamActiveTargetC();
        }
        if (_primusModel == PrimusModel::KD360S && brewing) {
            return 150.0f;
        }
        return getSteamIdleTargetC();
    }

    enum class PrimusFaultCode : uint8_t {
        None = 0,
        AcError,             // Stock4: pkt[1]==3 or faultMask bit0 (0x0001)
        BoilerEmptyOverheat, // Stock8: bit1 (0x0002) + probe<=2499 + T>=150C
        BoilerNtcError,      // Stockc: bit1 (0x0002)
        GroupNtcError,       // Stock4: bit2 (0x0004)
        SteamNtcError,       // Stock8: bit3 (0x0008)
        BoilerHeaterFail,    // Stock8: bit8 (0x0100) or ESP32 preheat stall
        SteamHeaterFail,     // Stock4: bit9 (0x0200)
        GroupHeaterFail,     // Stock0: bit10 (0x0400)
        SevereOverheat,      // ESP32 SSR-stuck safeguard: B>=112C / G>=115C / S>=213C
        BoilerFillFailed,    // Cold-boot fill timed out (anti-dry-boil)
        LinkLost,            // Stockc: UART heartbeat lost (>3s)
    };

    uint16_t getFaultMask() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _pbFaultMask;
    }
    PrimusFaultCode getActiveFault() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _activeFault;
    }
    void clearDismissableFault() {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_activeFault == PrimusFaultCode::BoilerHeaterFail ||
            _activeFault == PrimusFaultCode::BoilerFillFailed) {
            _boilerStallFault = false;
            _boilerFillFailed = false;
            _activeFault = PrimusFaultCode::None;
        }
    }
    bool isBoilerFilled() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _boilerFilled;
    }
    bool isBoilerFilling() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _boilerFilling;
    }
    bool hasBoilerWordMagicBypass() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _boilerWordMagicBypass;
    }
    bool isTankEmpty() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _tankEmpty;
    }
    uint16_t getWaterLevelAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _waterLevelAdc;
    }
    std::array<uint8_t, 4> getRxRaw19_22() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return {_rxRaw19_22[0], _rxRaw19_22[1], _rxRaw19_22[2], _rxRaw19_22[3]};
    }

    void setWaterFlowLimit(bool enabled) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _waterFlowLimit = enabled;
    }
    bool getWaterFlowLimit() const { return _waterFlowLimit; }
    void setManualBrewMaxSec(uint16_t sec) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _manualBrewMaxSec = sec;
    } // 0 = unlimited (3600s)
    uint16_t getManualBrewMaxSec() const { return _manualBrewMaxSec; }
    double getEffectiveManualBrewDurationS() const {
        return (_manualBrewMaxSec == 0) ? 3600.0 : static_cast<double>(_manualBrewMaxSec);
    }

    void setManualControlMode(ManualControlMode mode) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _manualMode = mode;
        if (mode == ManualControlMode::Pressure || mode == ManualControlMode::Flow) {
            const int maxSteps = (mode == ManualControlMode::Flow) ? 80 : 90;
            _manualQuantizedStep = (_paddleRatio > 0.01f)
                                       ? std::clamp(static_cast<int>(std::lround(_paddleRatio * static_cast<float>(maxSteps))), 0, maxSteps)
                                       : 0;
        } else {
            _manualQuantizedStep = 0;
        }
        _lastManualTargetP = 0.0f;
        _manualTouchControl = false;
    }
    ManualControlMode getManualControlMode() const { return _manualMode; }
    static constexpr float MANUAL_PRESSURE_MAX = 9.0f;
    static constexpr float MANUAL_FLOW_MAX = 8.0f;
    static constexpr float MANUAL_STEP = 0.1f;
    void setManualPreinfusionActive(bool active) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _manualPreinfusionActive = active;
    }
    bool isManualPreinfusionActive() const { return _manualPreinfusionActive; }
    void setManualFlowCap(float mlS) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _manualFlowCap = std::clamp(mlS, 0.0f, 10.0f);
    }
    float getManualFlowCap() const { return _manualFlowCap; }
    float getManualTargetValue() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_manualMode == ManualControlMode::ConstPressure) return _constPressureTarget;
        if (_manualMode == ManualControlMode::ConstFlow) return _constFlowTarget;
        return static_cast<float>(_manualQuantizedStep) * MANUAL_STEP;
    }
    int getManualQuantizedStep() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _manualQuantizedStep;
    }
    void setManualQuantizedStep(int step) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        const int maxSteps = (_manualMode == ManualControlMode::Flow) ? 80 : 90;
        _manualQuantizedStep = std::clamp(step, 0, maxSteps);
        _manualTouchControl = (_manualQuantizedStep > 0);
    }
    static constexpr float CONST_PRESSURE_MIN = 1.0f;
    static constexpr float CONST_PRESSURE_MAX = 12.0f;
    static constexpr float CONST_FLOW_MIN = 0.5f;
    static constexpr float CONST_FLOW_MAX = 6.0f;
    void setConstPressureTarget(float bar) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _constPressureTarget = (bar < CONST_PRESSURE_MIN) ? CONST_PRESSURE_MIN
                                                          : (bar > CONST_PRESSURE_MAX ? CONST_PRESSURE_MAX : bar);
    }
    float getConstPressureTarget() const { return _constPressureTarget; }
    void setConstFlowTarget(float mlS) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _constFlowTarget = (mlS < CONST_FLOW_MIN) ? CONST_FLOW_MIN
                                                  : (mlS > CONST_FLOW_MAX ? CONST_FLOW_MAX : mlS);
    }
    float getConstFlowTarget() const { return _constFlowTarget; }
    enum class PrimusModel : uint8_t {
        KD360X = 0, // Gear pump
        KD360S = 1, // Dual vibratory pump
    };

    enum class PrimusModelPref : uint8_t {
        Auto = 0,   // Auto-detect from factory NVS "MachineInfo"/"ModelName"
        KD360X = 1, // Force KD360X
        KD360S = 2, // Force KD360S
    };

    struct PrimusPidTuning {
        bool overrideEnabled = false;
        float pressKp = 3.0f;
        float pressKi = 1.0f;
        float pressKd = 0.0f;
        float pressHighKi = 6.0f;
        float flowKp = 3.0f;
        float flowKi = 3.0f;
        float flowKd = 0.15f;
        float flowMaxDuty = 100.0f;
        uint16_t pressSampleMs = 300;
        uint16_t flowSampleMs = 500;
        uint16_t txIntervalMs = 100;
    };

    static PrimusPidTuning makeStockTuning(PrimusModel model) {
        PrimusPidTuning t{};
        if (model == PrimusModel::KD360S) {
            t.pressKp = 3.0f;
            t.pressKi = 0.8f;
            t.pressKd = 0.0f;
            t.pressHighKi = 3.0f;
            t.flowKp = 2.0f;
            t.flowKi = 4.0f;
            t.flowKd = 0.05f;
            t.flowMaxDuty = 60.0f;
            t.pressSampleMs = 300;
            t.flowSampleMs = 500;
            t.txIntervalMs = 100;
        }
        return t;
    }

    void setPrimusModel(PrimusModel model) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _modelPref = (model == PrimusModel::KD360S) ? PrimusModelPref::KD360S : PrimusModelPref::KD360X;
        _primusModel = model;
        updateStockPidGains();
    }
    void setModelPref(PrimusModelPref pref) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _modelPref = pref;
        if (pref == PrimusModelPref::Auto) {
            _primusModel = _detectedModel;
        } else {
            _primusModel = (pref == PrimusModelPref::KD360S) ? PrimusModel::KD360S : PrimusModel::KD360X;
        }
        updateStockPidGains();
    }
    PrimusModelPref getModelPref() const { return _modelPref; }
    PrimusModel getDetectedModel() const { return _detectedModel; }
    PrimusModel getPrimusModel() const { return _primusModel; }
    const char *getModelName() const { return (_primusModel == PrimusModel::KD360S) ? "KD360S" : "KD360X"; }

    void setPrimusPidTuning(const PrimusPidTuning &tuning) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _pidTuning = tuning;
        _pidTuning.pressKp = std::clamp(_pidTuning.pressKp, 0.1f, 20.0f);
        _pidTuning.pressKi = std::clamp(_pidTuning.pressKi, 0.0f, 20.0f);
        _pidTuning.pressKd = std::clamp(_pidTuning.pressKd, 0.0f, 5.0f);
        _pidTuning.pressHighKi = std::clamp(_pidTuning.pressHighKi, 0.0f, 20.0f);
        _pidTuning.flowKp = std::clamp(_pidTuning.flowKp, 0.1f, 20.0f);
        _pidTuning.flowKi = std::clamp(_pidTuning.flowKi, 0.0f, 20.0f);
        _pidTuning.flowKd = std::clamp(_pidTuning.flowKd, 0.0f, 5.0f);
        _pidTuning.flowMaxDuty = std::clamp(_pidTuning.flowMaxDuty, 20.0f, 100.0f);
        _pidTuning.pressSampleMs = std::clamp<uint16_t>(_pidTuning.pressSampleMs, 50, 1000);
        _pidTuning.flowSampleMs = std::clamp<uint16_t>(_pidTuning.flowSampleMs, 50, 1000);
        _pidTuning.txIntervalMs = std::clamp<uint16_t>(_pidTuning.txIntervalMs, 40, 200);
        updateStockPidGains();
    }
    struct ThermalPidTuning {
        float boilerKp = 10.0f;
        float boilerKi = 7.0f;
        float boilerKd = 5.0f;
        float boilerFf = 0.0f;
        float groupKp = 3.2f;
        float groupKi = 1.2f;
        float groupKd = 0.0f;
        float groupFf = 0.0f;
        uint16_t sampleMs = 1000;
    };

    ThermalPidTuning getThermalPidTuning() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _thermalPid;
    }
    void setThermalPidTuning(const ThermalPidTuning &t, bool persist = true);
    void loadThermalPidTuning();

    struct FlowFeedforwardConfig {
        float a0 = 0.0f; // Base offset (%)
        float a1 = 0.0f; // Flow slope (%/ml/s)
        float a2 = 0.0f; // Pressure slope (%/bar)
        float a3 = 0.0f; // Flow*Pressure cross term (%/((ml/s)*bar))
        bool isEnabled() const {
            return (fabsf(a0) > 1e-4f || fabsf(a1) > 1e-4f || fabsf(a2) > 1e-4f || fabsf(a3) > 1e-4f);
        }
    };
    FlowFeedforwardConfig getFlowFeedforward() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _flowFf;
    }
    void setFlowFeedforward(const FlowFeedforwardConfig &cfg, bool persist = true);
    void loadFlowFeedforward();

    bool isPaddleEnabled() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _paddleEnabled;
    }
    void setPaddleEnabled(bool enabled, bool persist = true);
    void loadPaddleSettings();
    int getLastRawPaddleAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _lastRawPaddleAdc;
    }
    int getLastRawPressureAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _lastRawPressureAdc;
    }
    uint16_t getMinPressureAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _minPressureAdc;
    }
    float getUnclippedPressureBar() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return static_cast<float>(_lastRawPressureAdc) * _pressureSlope + _presIntercept;
    }
    uint16_t getMinPaddleAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _minPaddleAdc;
    }
    uint16_t getMaxPaddleAdc() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _maxPaddleAdc;
    }
    bool isPaddleIdleSeen() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _paddleIdleSeen;
    }
    bool isPaddleBrewActive() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _paddleBrewActive;
    }

    PrimusPidTuning getPrimusPidTuning() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _pidTuning;
    }

    void setPumpGainLevel(uint8_t level) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _pumpGainLevel = (level > 2) ? 2 : level;
        updateStockPidGains();
    }
    uint8_t getPumpGainLevel() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _pumpGainLevel;
    }
    float getPumpGainMultiplier() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return (_pumpGainLevel == 0) ? 0.4f : ((_pumpGainLevel == 1) ? 0.7f : 1.0f);
    }
    float getPaddleRatio() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _paddleRatio;
    }
    uint8_t getLastPumpDuty() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _lastPumpDuty;
    }
    void setPumpLimiterRange(float range) {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _limiterRange = (range > 0.0f) ? range : 0.0f;
    }
    bool isSoftLimiterActive() const {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _softLimiterActive;
    }

#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    static volatile int qemuPaddleAdc;
    static volatile int qemuPressureAdc;
#endif

  private:
    static constexpr uint8_t PIN_PADDLE_ADC = 4;
    static constexpr uint8_t PIN_PRESSURE_ADC = 19;
    static constexpr uint32_t TX_INTERVAL_MS = 100;
    static constexpr uint32_t RX_TIMEOUT_MS = 3000;

    uint32_t getEffectiveTxIntervalMs() const {
        return _pidTuning.overrideEnabled ? static_cast<uint32_t>(_pidTuning.txIntervalMs) : TX_INTERVAL_MS;
    }
    float getEffectiveFlowMaxDuty() const {
        if (_pidTuning.overrideEnabled) {
            return _pidTuning.flowMaxDuty;
        }
        return 100.0f;
    }

    void controlStep();
    void dispatchPendingCallbacks();
    void pollUartRx();
    void handleRxPacket(const uint8_t *pkt);
    void sendTxPacket();
    void readLocalSensors();
    void loadFactoryCalibration();
    void loadFactoryModel();
    void loadFactoryBoilerWord();
    void initHeaterPids();
    void updateBoilerFillState(uint32_t now);
    bool updateSafetyMonitors(uint32_t now, bool linkHealthy, bool brewActive,
                              bool boilerHeaterOn, float boilerTargetComp);
    void emitSystemReady();
    void updateStockPidGains();
    void configureStockPressurePid(uint32_t nowMs);
    void configureStockFlowPid(uint32_t nowMs);
    void resetPumpPid();
    uint8_t computePumpDuty(uint32_t nowMs);

    // Standard Arduino PID_v1 implementation for Primus pump control
    // with smooth shrinkage deadband, P_ON_E + DIRECT,
    // and derivative-on-measurement.
    struct StockPrimusPid {
        float dispKp = 0.0f;
        float dispKi = 0.0f;
        float dispKd = 0.0f;
        float kp = 0.0f;
        float ki = 0.0f;
        float kd = 0.0f;
        float outMin = 0.0f;
        float outMax = 100.0f;
        float deadband = 0.1f;
        float outputSum = 0.0f;
        float lastInput = 0.0f;
        float output = 0.0f;
        uint32_t sampleTimeMs = 300;
        uint32_t lastTimeMs = 0;
        bool inAuto = false;

        void setTunings(float newKp, float newKi, float newKd);
        void setSampleTime(uint32_t newSampleTimeMs);
        void setOutputLimits(float minVal, float maxVal);
        void setOutputSum(float val) { outputSum = val; }
        void setDeadband(float db) { deadband = db; }
        bool getMode() const { return inAuto; }
        void setMode(bool autoMode, float currentInput, uint32_t nowMs);
        void initialize(float currentInput, uint32_t nowMs);
        bool compute(float setpoint, float input, uint32_t nowMs);
        void reset() {
            inAuto = false;
            outputSum = 0.0f;
            lastInput = 0.0f;
            output = 0.0f;
            deadband = 0.1f;
            lastTimeMs = 0;
        }
    };

    enum class ActiveInnerLoop : uint8_t {
        None = 0,
        Pressure,
        Flow,
        DirectPower,
    };

#ifdef GAGGIMATE_SIM
    HardwareSerial *_uartPort = nullptr;
#else
    HardwareSerial *_uartPort = &Serial1;
#endif
    uint8_t _uartRxPin = 2;
    uint8_t _uartTxPin = 1;
    uint32_t _uartBaud = 19200;

    bool _initialized = false;
    bool _connected = false;
    bool _systemInfoSent = false;
    uint32_t _lastRxAt = 0;
    uint32_t _lastTxAt = 0;
    uint32_t _lastLogAt = 0;
    uint32_t _bootAt = 0;

    // Rx ring buffer for 28-byte 'g' packets
    uint8_t _rxBuf[28]{};
    size_t _rxPos = 0;

    // Power board telemetry from 'g' packet
    uint8_t _pbStatus = 0;
    uint8_t _prevPbStatus = 0;
    uint16_t _pbFaultMask = 0;
    uint16_t _prevFaultMask = 0;
    uint8_t _boilerTempC = 25;
    uint8_t _groupTempC = 25;
    uint8_t _steamTempC = 25;
    uint16_t _flowPulses = 0;
    uint16_t _prevFlowPulses = 0;
    uint32_t _prevFlowMs = 0;
    float _flowMlS = 0.0f;
    uint16_t _waterLevelAdc = 3000;
    float _shotWaterMl = 0.0f;
    bool _prevBrewActive = false;
    bool _tankEmpty = false;
    bool _sensorTankEmpty = false;
    bool _dryRunTankEmpty = false;
    bool _prevUserPumpOn = false;
    uint32_t _dryRunStartMs = 0;
    uint32_t _rx22BrewDrySinceMs = 0; // Stock KD360S8: RX[22] mid-brew low-flow timer (3s)
    bool _alarmBits[4]{};
    uint8_t _rxRaw19_22[4]{'0', '0', '0', '0'};
    uint8_t _prevRxRaw19_22[4]{'0', '0', '0', '0'};
    uint8_t _pbEcho23 = 0;
    uint8_t _prevPbEcho23 = 0;
    bool _pbEcho23Init = false;

    // Boiler fill state machine
#if defined(QEMU_BUILD) || defined(GAGGIMATE_SIM)
    bool _boilerFilled = true;
#else
    bool _boilerFilled = false;
#endif
    bool _boilerFilling = false;
    bool _boilerFillPaused = false;      // True when paused mid-fill due to empty tank (preserves time & pulses)
    bool _boilerWordMagicBypass = false; // Factory NVS Settings/BoilerWord == 17801 (0x4589)
    bool _coldBootFillCheckDone = false;
    bool _boilerFillFailed = false;
    bool _preheatDone = false;           // Stock KD360S7: latches true once coffee boiler reaches target
    uint32_t _boilerCheckWindowStartMs = 0; // Stock8: 30s startup detection window
    uint32_t _boilerFullSinceMs = 0;        // Stock8: >= 2500 stable for 2000ms
    uint32_t _boilerLowSinceMs = 0;         // Stockf: < 2500 stable for 5000ms
    uint32_t _boilerFillActiveMs = 0;       // Stock8: 30000ms active fill timer (pauses on tank empty)
    uint32_t _boilerFillLastTickMs = 0;
    uint16_t _boilerFillStartPulses = 0;
    uint32_t _boilerFillAccumPulses = 0;    // Accumulated pulses across tank-empty pauses

    // Stock pkt[3..4] + ESP32 independent safety latches
    PrimusFaultCode _activeFault = PrimusFaultCode::None;
    uint32_t _severeOverheatStartMs = 0;
    bool _severeOverheatLatched = false;
    uint32_t _boilerStallStartMs = 0;
    uint8_t _boilerStallStartTempC = 0;
    bool _boilerStallFault = false;

    // Factory NVS calibration (namespace "Calibration", stock KD360X defaults)
    uint16_t _minPressureAdc = 540;
    float _pressureSlope = 0.008f;
    float _presIntercept = -3.0246f;
    uint16_t _minPaddleAdc = 2000;
    uint16_t _maxPaddleAdc = 4000;

    // Local ADC readings
    float _pressureBar = 0.0f;
    float _pressureScale = 1.0f;
    bool _paddleBrewActive = false;
    bool _paddleIdleSeen = false; // Stock KD360Sa: never trigger brew until paddle seen at idle
    int _lastRawPaddleAdc = 0;
    int _lastRawPressureAdc = 0;
    bool _paddleEnabled = false;
    uint8_t _paddleIdleStableCnt = 0;
    uint8_t _paddleEngageStableCnt = 0;
    float _paddleRatio = 0.0f; // 0.0..1.0 stepless paddle position

    // Stock WPM Primus (KD360X / KD360S) model & 4 PID controllers:
    // PID #1: Coffee boiler temp (10.0, 7.0, 5.0)
    // PID #2: Group head temp (3.2, 1.2, 0.0)
    // PID #3: Steam heater temp (1.0, 0.2, 0.1)
    // PID #4: Brew pump pressure/flow (_pumpPid)
    PrimusModel _detectedModel = PrimusModel::KD360X;
    PrimusModelPref _modelPref = PrimusModelPref::Auto;
    PrimusModel _primusModel = PrimusModel::KD360X;
    PrimusPidTuning _pidTuning{};
    ThermalPidTuning _thermalPid{};
    FlowFeedforwardConfig _flowFf{};
    StockPrimusPid _boilerTempPid{};
    StockPrimusPid _groupTempPid{};
    StockPrimusPid _steamTempPid{};
    StockPrimusPid _pumpPid{};
    StockPrimusPid _flowCapPid{};  // Parallel closed-loop flow limiter for pressure mode (bumpless min-override)
    StockPrimusPid _pressCapPid{}; // Parallel closed-loop pressure limiter for flow mode (bumpless min-override)
    uint8_t _pumpGainLevel = 2; // KD360X: 0.4x/0.7x/1.0x; KD360S: Stage-3 Ki 1.0/2.0/3.0
    float _pidGains[6]{3.0f, 1.0f, 0.0f, 3.0f, 6.0f, 0.0f}; // [0..2] primary, [3..5] high-I
    ActiveInnerLoop _activeInnerLoop = ActiveInnerLoop::None;
    uint8_t _pressureStage = 0; // 0..3 dynamic gain scheduler
    uint32_t _pressureStageStartMs = 0;
    uint32_t _pressureStableStartMs = 0;
    float _prevPressForRate = 0.0f;
    uint32_t _prevPressRateMs = 0;
    float _pressRateBarS = 0.0f; // Smoothed dP/dt (bar/s) for sliding-mode predictive brake
    bool _flowPrimed = false; // Stock KD360S0..4: cap 60% + low Ki until flow >= 0.3 ml/s
    float _flowSteadyKp = 1.8f;
    float _flowSteadyKi = 2.0f;
    float _flowSteadyKd = 0.35f;
    bool _wasPumpOn = false;
    PumpControlMode _prevPumpMode = PumpControlMode::Power;
    ManualControlMode _manualMode = ManualControlMode::Off;
    ManualControlMode _prevManualMode = ManualControlMode::Off;
    float _constPressureTarget = 9.0f;
    float _constFlowTarget = 2.5f;
    uint8_t _lastPumpDuty = 0;

    uint8_t _steamPowerLevel = 4; // 1..7 lv (stock pulse table, default 4)
    uint16_t _steamPulseOnMs = 70; // 70ms for 50Hz regions (3C/DE/RU), 90ms for KR 60Hz (from NVS MachineInfo/GlobalRegion)
    bool _steamDispensing = false;
    uint32_t _steamStartedAt = 0;
    bool _prevSteamActive = false;
    bool _kd360xSteamPostRecovery = false;
    uint32_t _kd360xSteamActiveSinceMs = 0;
    bool _waterFlowLimit = true;
    uint16_t _manualBrewMaxSec = 180; // 0 = unlimited (3600s), default 180s
    bool _manualPreinfusionActive = false;
    float _manualFlowCap = 4.5f;      // Anti-surge flow guard (ml/s) for manual pressure mode (0 = off)
    int _manualQuantizedStep = 0;     // 0.1-unit quantized step (0..90 for 0..9bar, 0..80 for 0..8ml/s)
    bool _manualTouchControl = false; // True while user controls manual target via touchscreen arc
    float _lastManualTargetP = 0.0f;

    // Desired control state from GaggiMate Controller
    bool _brewBoilerActive = false;
    float _brewTargetC = 93.0f;
    bool _steamBoilerActive = false;
    float _steamTargetC = STEAM_IDLE_TARGET_C;

    PumpControlMode _pumpMode = PumpControlMode::Power;
    float _pumpPower = 0.0f;
    float _targetPressure = 0.0f;
    float _targetFlow = 0.0f;
    float _limiterRange = 0.0f;
    bool _softLimiterActive = false;

    bool _brewValveOpen = false;
    bool _altRelayOpen = false;
    bool _refillRelayOpen = false;
    bool _waterValveOpen = false;

    std::array<uint8_t, 37> _lastTx{};
    PrimusShotSample _shotRecBuf[MAX_SHOT_SAMPLES]{};
    size_t _shotRecCount = 0;
    bool _shotRecActive = false;
    uint32_t _shotRecStartMs = 0;
    uint32_t _shotRecLastMs = 0;
    bool _rxReplyPending = false;
    bool _uartStarted = false;
    struct PendingSensorSnapshot {
        bool pending = false;
        float boilerC = 0.0f;
        float steamC = 0.0f;
        float pressureBar = 0.0f;
        float flowMlS = 0.0f;
        float puckFlowMlS = 0.0f;
        float puckResistance = 0.0f;
        float pumpDutyPct = 0.0f;
        float heaterPowerPct = 0.0f;
        float shotWaterMl = 0.0f;
        bool tankOk = true;
    };

    struct PendingCallbacks {
        static constexpr size_t BTN_QUEUE_CAP = 8;
        bool connPending = false;
        bool connValue = false;
        bool sysInfoPending = false;
        const char *sysInfoHwName = nullptr;
        PendingSensorSnapshot sensor{};
        bool errorPending = false;
        int errorCode = 0;
        bool btnQueue[BTN_QUEUE_CAP]{};
        uint8_t btnHead = 0;
        uint8_t btnTail = 0;
        uint8_t btnCount = 0;

        void pushButton(bool pressed) {
            if (btnCount >= BTN_QUEUE_CAP) {
                btnHead = static_cast<uint8_t>((btnHead + 1) % BTN_QUEUE_CAP);
                btnCount--;
            }
            btnQueue[btnTail] = pressed;
            btnTail = static_cast<uint8_t>((btnTail + 1) % BTN_QUEUE_CAP);
            btnCount++;
        }
        bool popButton(bool &pressed) {
            if (btnCount == 0) {
                return false;
            }
            pressed = btnQueue[btnHead];
            btnHead = static_cast<uint8_t>((btnHead + 1) % BTN_QUEUE_CAP);
            btnCount--;
            return true;
        }
    };

    float _puckFlowMlS = 0.0f;
    float _puckPrevPressBar = 0.0f;
    float _puckPressRateBarS = 0.0f;
    uint32_t _puckFlowLastMs = 0;
    float _puckResistance = 0.0f;
    PendingCallbacks _pendingCb{};
    mutable std::recursive_mutex _stateMutex;
#if !defined(GAGGIMATE_SIM)
    volatile bool _earlyKeepaliveRunning = false;
    volatile bool _earlyKeepaliveExited = true;
    static void earlyKeepaliveTask(void *arg);
    volatile bool _controlTaskRunning = false;
    TaskHandle_t _controlTaskHandle = nullptr;
    static void controlTask(void *arg);
#endif

    ConnectionCallback _connCb;
    IncompatibleCallback _incompatibleCb;
    std::function<void()> _sendFailedCb;
    SystemInfoCallback _systemInfoCb;
    SensorCallback _sensorCb;
    ButtonCallback _buttonCb;
    AutotuneResultCallback _autotuneResultCb;
    VolumetricCallback _volumetricCb;
    ScaleCallback _scaleCb;
    SteamLevelCallback _steamLevelCb;
    TankLevelCallback _tankLevelCb;
    MachineHardwareCallback _machineHardwareCb;
    TofCallback _tofCb;
    ErrorCallback _errorCb;
};

#endif // PRIMUS_CONTROLLER_CLIENT_H
