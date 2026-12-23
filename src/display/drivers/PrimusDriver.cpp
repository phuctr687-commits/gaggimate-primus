#include "PrimusDriver.h"
#include <display/drivers/common/LV_Helper.h>

PrimusDriver *PrimusDriver::instance = nullptr;

void PrimusDriver::init() {
    Serial.println("PrimusDriver initializing (ST7701S 480x480 + GT911)...");
    if (!panel.begin()) {
        Serial.println("Error: failed to initialize PrimusPanel");
        delay(5000);
        ESP.restart();
    }
    beginLvglHelper(panel);
}
