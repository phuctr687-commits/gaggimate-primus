#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <display/drivers/common/Display.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>

class TouchDrvInterface;

class PrimusPanel : public Display {
  public:
    PrimusPanel();
    ~PrimusPanel() override;

    bool begin();
    void setBrightness(uint8_t level);

    uint16_t width() override { return 480; }
    uint16_t height() override { return 480; }
    uint8_t getPoint(int16_t *x_array, int16_t *y_array, uint8_t get_point = 1) override;
    void pushColors(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t *data) override;
    bool supportsDirectMode() override { return false; }

    esp_lcd_panel_handle_t getPanelHandle() const { return _panelDrv; }

    // Optional QEMU touch injection hook (can be written via GDB or test harness)
    static volatile int16_t qemuTouchX;
    static volatile int16_t qemuTouchY;
    static volatile uint8_t qemuTouchPressed;

  private:
    void initST7701S();
    void swSpiWrite9(uint8_t isData, uint8_t val);
    void writeCommand(uint8_t cmd);
    void writeData(uint8_t data);
    void initRGBPanel();
    bool initTouch();

    esp_lcd_panel_handle_t _panelDrv = nullptr;
    TouchDrvInterface *_touchDrv = nullptr;
    uint8_t _brightness = 100;
};
