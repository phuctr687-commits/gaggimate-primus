#ifndef PRIMUSDRIVER_H
#define PRIMUSDRIVER_H

#include "Driver.h"
#include <display/drivers/Primus/PrimusPanel.h>

class PrimusDriver : public Driver {
  public:
    bool isCompatible() override { return true; }
    void init() override;
    void setBrightness(int brightness) override { panel.setBrightness(static_cast<uint8_t>(brightness)); }
    bool supportsSDCard() override { return false; }
    bool installSDCard() override { return false; }
    bool supportsUART() override { return true; }
    UartConf getUARTConf() override { return {UART_TX_PIN, UART_RX_PIN}; }

    PrimusPanel &getPanel() { return panel; }

    static PrimusDriver *getInstance() {
        if (instance == nullptr) {
            instance = new PrimusDriver();
        }
        return instance;
    }

  private:
    static PrimusDriver *instance;
    PrimusPanel panel;

    static constexpr uint8_t UART_TX_PIN = 1;
    static constexpr uint8_t UART_RX_PIN = 2;

    PrimusDriver() = default;
};

#endif // PRIMUSDRIVER_H
