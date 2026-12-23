#include "PrimusPanel.h"
#include <TouchDrvGT911.hpp>
#include <display/drivers/common/RGBPanelInit.h>
#include <driver/gpio.h>
#ifdef QEMU_BUILD
#include <cstdio>
#include <cstring>
#include <esp_heap_caps.h>
#endif

namespace {
// Recovered WPM Primus (KD360X / KD360S) pinout
constexpr int PIN_LCD_CS = 40;
constexpr int PIN_LCD_SCK = 48;  // shared with B0 after init
constexpr int PIN_LCD_MOSI = 47; // shared with B1 after init

constexpr int PIN_LCD_DE = 38;
constexpr int PIN_LCD_VSYNC = 0;
constexpr int PIN_LCD_HSYNC = 45;
constexpr int PIN_LCD_PCLK = 39;
constexpr int PIN_LCD_BL = 41; // Backlight PWM (LEDC ch0, active HIGH)
constexpr int LCD_BL_LEDC_CH = 0;

constexpr int PIN_TOUCH_SDA = 6;
constexpr int PIN_TOUCH_SCL = 5;

// ST7701S 480x480 RGB panel initialization sequence
static const lcd_init_cmd_t primus_st7701_init_cmds[] = {
    {0xFF, {0x77, 0x01, 0x00, 0x00, 0x13}, 5},
    {0xEF, {0x08}, 1},
    {0xFF, {0x77, 0x01, 0x00, 0x00, 0x10}, 5},
    {0xC0, {0x3B, 0x00}, 2},
    {0xC1, {0x10, 0x0C}, 2},
    {0xC2, {0x07, 0x0A}, 2},
    {0xC7, {0x00}, 1},
    {0xCC, {0x10}, 1},
    {0xCD, {0x08}, 1},
    {0xB0, {0x05, 0x12, 0x98, 0x0E, 0x0F, 0x07, 0x07, 0x09, 0x09, 0x23, 0x05, 0x52, 0x0F, 0x67, 0x2C, 0x11}, 16},
    {0xB1, {0x0B, 0x11, 0x97, 0x0C, 0x12, 0x06, 0x06, 0x08, 0x08, 0x22, 0x03, 0x51, 0x11, 0x66, 0x2B, 0x0F}, 16},
    {0xFF, {0x77, 0x01, 0x00, 0x00, 0x11}, 5},
    {0xB0, {0x5D}, 1},
    {0xB1, {0x2D}, 1},
    {0xB2, {0x81}, 1},
    {0xB3, {0x80}, 1},
    {0xB5, {0x4E}, 1},
    {0xB7, {0x85}, 1},
    {0xB8, {0x20}, 1},
    {0xC1, {0x78}, 1},
    {0xC2, {0x78}, 1},
    {0xD0, {0x88}, 1},
    {0xE0, {0x00, 0x00, 0x02}, 3},
    {0xE1, {0x06, 0x30, 0x08, 0x30, 0x05, 0x30, 0x07, 0x30, 0x00, 0x33, 0x33}, 11},
    {0xE2, {0x11, 0x11, 0x33, 0x33, 0xF4, 0x00, 0x00, 0x00, 0xF4, 0x00, 0x00, 0x00}, 12},
    {0xE3, {0x00, 0x00, 0x11, 0x11}, 4},
    {0xE4, {0x44, 0x44}, 2},
    {0xE5, {0x0D, 0xF5, 0x30, 0xF0, 0x0F, 0xF7, 0x30, 0xF0, 0x09, 0xF1, 0x30, 0xF0, 0x0B, 0xF3, 0x30, 0xF0}, 16},
    {0xE6, {0x00, 0x00, 0x11, 0x11}, 4},
    {0xE7, {0x44, 0x44}, 2},
    {0xE8, {0x0C, 0xF4, 0x30, 0xF0, 0x0E, 0xF6, 0x30, 0xF0, 0x08, 0xF0, 0x30, 0xF0, 0x0A, 0xF2, 0x30, 0xF0}, 16},
    {0xE9, {0x36, 0x01}, 2},
    {0xEB, {0x00, 0x01, 0xE4, 0xE4, 0x44, 0x88, 0x40}, 7},
    {0xED, {0xFF, 0x10, 0xAF, 0x76, 0x54, 0x2B, 0xCF, 0xFF, 0xFF, 0xFC, 0xB2, 0x45, 0x67, 0xFA, 0x01, 0xFF}, 16},
    {0xEF, {0x08, 0x08, 0x08, 0x45, 0x3F, 0x54}, 6},
    {0xFF, {0x77, 0x01, 0x00, 0x00, 0x00}, 5},
    {0x11, {0x00}, 0x80}, // Sleep Out + 120ms delay
    {0x3A, {0x66}, 1},
    {0x36, {0x00}, 1},
    {0x35, {0x00}, 1},
    {0x29, {0x00}, 0},    // Display ON
    {0x00, {0x00}, 0xFF}, // End sentinel
};

#ifdef QEMU_BUILD
uint16_t *g_qemuFb = nullptr;
#endif
} // namespace

volatile int16_t PrimusPanel::qemuTouchX = 0;
volatile int16_t PrimusPanel::qemuTouchY = 0;
volatile uint8_t PrimusPanel::qemuTouchPressed = 0;

PrimusPanel::PrimusPanel() = default;

PrimusPanel::~PrimusPanel() {
    if (_panelDrv) {
        esp_lcd_panel_del(_panelDrv);
        _panelDrv = nullptr;
    }
    if (_touchDrv) {
        delete _touchDrv;
        _touchDrv = nullptr;
    }
}

bool PrimusPanel::begin() {
    if (_panelDrv) {
        return true;
    }

    // Keep backlight off during panel init, then enable via LEDC PWM
    pinMode(PIN_LCD_BL, OUTPUT);
    digitalWrite(PIN_LCD_BL, LOW);

    initST7701S();
    initRGBPanel();
    initTouch(); // Non-fatal if GT911 is absent (e.g. QEMU)

    ledcSetup(LCD_BL_LEDC_CH, 5000, 8);
    ledcWrite(LCD_BL_LEDC_CH, 0);
    ledcAttachPin(PIN_LCD_BL, LCD_BL_LEDC_CH);
    _brightness = 0; // Keep backlight off until DefaultUI::init() flushes the first frame
    return true;
}

void PrimusPanel::swSpiWrite9(uint8_t isData, uint8_t val) {
    // Match stock KD360S software SPI Mode 0 panel init timing:
    // SCK idles LOW; set MOSI, pulse SCK HIGH then LOW for D/C bit + 8 data bits.
    digitalWrite(PIN_LCD_MOSI, isData ? HIGH : LOW);
    digitalWrite(PIN_LCD_SCK, HIGH);
    digitalWrite(PIN_LCD_SCK, LOW);

    for (int bit = 7; bit >= 0; --bit) {
        digitalWrite(PIN_LCD_MOSI, (val >> bit) & 0x01);
        digitalWrite(PIN_LCD_SCK, HIGH);
        digitalWrite(PIN_LCD_SCK, LOW);
    }
}

void PrimusPanel::writeCommand(uint8_t cmd) {
    digitalWrite(PIN_LCD_CS, LOW);
    swSpiWrite9(0, cmd);
    digitalWrite(PIN_LCD_CS, HIGH);
}

void PrimusPanel::writeData(uint8_t data) {
    digitalWrite(PIN_LCD_CS, LOW);
    swSpiWrite9(1, data);
    digitalWrite(PIN_LCD_CS, HIGH);
}

void PrimusPanel::initST7701S() {
    pinMode(PIN_LCD_CS, OUTPUT);
    pinMode(PIN_LCD_SCK, OUTPUT);
    pinMode(PIN_LCD_MOSI, OUTPUT);
    digitalWrite(PIN_LCD_CS, HIGH);
    digitalWrite(PIN_LCD_SCK, LOW);
    digitalWrite(PIN_LCD_MOSI, LOW);
    delay(10);

    for (size_t i = 0; primus_st7701_init_cmds[i].databytes != 0xff; ++i) {
        const auto &cmd = primus_st7701_init_cmds[i];
        const uint8_t len = cmd.databytes & 0x7f;
        digitalWrite(PIN_LCD_CS, LOW);
        swSpiWrite9(0, cmd.cmd);
        for (uint8_t j = 0; j < len; ++j) {
            swSpiWrite9(1, cmd.data[j]);
        }
        digitalWrite(PIN_LCD_CS, HIGH);
        if (cmd.databytes & 0x80) {
            delay(120);
        }
    }

    // Release shared B0/B1 pins before esp_lcd RGB peripheral claims them
    digitalWrite(PIN_LCD_CS, HIGH);
    pinMode(PIN_LCD_SCK, INPUT);
    pinMode(PIN_LCD_MOSI, INPUT);
}

void PrimusPanel::initRGBPanel() {
    esp_lcd_rgb_panel_config_t panel_config = {
        .clk_src = LCD_CLK_SRC_PLL160M,
        .timings =
            {
                // Match LilyGo-T-RGB & Waveshare ST7701S (7 MHz) to prevent ESP32-S3 OPI PSRAM
                // RGB DMA FIFO underruns (horizontal frame shift / ghosting during WiFi+BLE+LVGL load)
                .pclk_hz = 7 * 1000 * 1000,
                .h_res = 480,
                .v_res = 480,
                .hsync_pulse_width = 10,
                .hsync_back_porch = 10,
                .hsync_front_porch = 10,
                .vsync_pulse_width = 2,
                .vsync_back_porch = 12,
                .vsync_front_porch = 14,
                .flags =
                    {
                        .hsync_idle_low = 0,
                        .vsync_idle_low = 0,
                        .de_idle_high = 0,
                        .pclk_active_neg = 0,
                        .pclk_idle_high = 0,
                    },
            },
        .data_width = 16,
        .psram_trans_align = 64,
        .hsync_gpio_num = PIN_LCD_HSYNC,
        .vsync_gpio_num = PIN_LCD_VSYNC,
        .de_gpio_num = PIN_LCD_DE,
        .pclk_gpio_num = PIN_LCD_PCLK,
        .data_gpio_nums =
            {
                48, 47, 21, 14, 13,     // B0..B4
                12, 11, 10, 9, 46, 3,   // G0..G5
                8, 18, 17, 16, 15,      // R0..R4
            },
        .disp_gpio_num = GPIO_NUM_NC,
        .on_frame_trans_done = nullptr,
        .user_ctx = nullptr,
        .flags =
            {
                .fb_in_psram = 1,
            },
    };

    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &_panelDrv));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(_panelDrv));
    ESP_ERROR_CHECK(esp_lcd_panel_init(_panelDrv));
#ifdef QEMU_BUILD
    if (!g_qemuFb) {
        g_qemuFb = static_cast<uint16_t *>(heap_caps_calloc(480 * 480, sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    }
    if (g_qemuFb) {
        ESP_LOGI("PrimusPanel", "[QEMU] FB_ADDR=0x%08x", static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_qemuFb)));
    }
#endif
}

bool PrimusPanel::initTouch() {
    Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL);
    Wire.setTimeOut(50);

    auto probeAddr = [](uint8_t addr) -> bool {
        Wire.beginTransmission(addr);
        return Wire.endTransmission() == 0;
    };

    uint8_t foundAddr = 0;
    if (probeAddr(GT911_SLAVE_ADDRESS_L)) {
        foundAddr = GT911_SLAVE_ADDRESS_L;
    } else if (probeAddr(GT911_SLAVE_ADDRESS_H)) {
        foundAddr = GT911_SLAVE_ADDRESS_H;
    }

    if (foundAddr != 0) {
        auto *gt = new TouchDrvGT911();
        if (gt->begin(Wire, foundAddr, PIN_TOUCH_SDA, PIN_TOUCH_SCL)) {
            _touchDrv = gt;
            ESP_LOGI("PrimusPanel", "GT911 touch initialized at 0x%02X", foundAddr);
            return true;
        }
        delete gt;
    }
    _touchDrv = nullptr;
    ESP_LOGW("PrimusPanel", "GT911 touch not detected (expected in QEMU)");
    return false;
}

void PrimusPanel::setBrightness(uint8_t level) {
    if (level > 16) {
        level = 16;
    }
    _brightness = level;
    const uint32_t duty = (level == 0) ? 0 : (level >= 16 ? 255 : (static_cast<uint32_t>(level) * 255U) / 16U);
    ledcWrite(LCD_BL_LEDC_CH, duty);
}

uint8_t PrimusPanel::getPoint(int16_t *x_array, int16_t *y_array, uint8_t get_point) {
    if (qemuTouchPressed) {
        if (x_array && y_array && get_point > 0) {
            x_array[0] = qemuTouchX;
            y_array[0] = qemuTouchY;
        }
        return 1;
    }
    if (_touchDrv) {
        return _touchDrv->getPoint(x_array, y_array, get_point);
    }
    return 0;
}

void PrimusPanel::pushColors(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t *data) {
#ifdef QEMU_BUILD
    if (g_qemuFb && data) {
        for (uint16_t row = 0; row < height; ++row) {
            if (y + row < 480 && x < 480) {
                const uint16_t copyW = (x + width <= 480) ? width : static_cast<uint16_t>(480 - x);
                std::memcpy(&g_qemuFb[(y + row) * 480 + x], &data[row * width], copyW * sizeof(uint16_t));
            }
        }
    }
#endif
    if (_panelDrv) {
        esp_lcd_panel_draw_bitmap(_panelDrv, x, y, width, height, data);
    }
}
