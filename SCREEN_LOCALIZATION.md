# On-Device Screen Localization Guide

**Language:** English | [简体中文](SCREEN_LOCALIZATION.zh-CN.md)

> **Why is the machine screen still all English after changing the WebUI language?**
>
> GaggiMate's embedded **WebUI** (`web/`) has a built-in multi-language switcher, whereas the **on-device touchscreen UI** (LVGL under `src/display/ui/default/`) has **no runtime i18n/translation layer** — all on-screen strings are hardcoded in C/C++ and rendered using Montserrat ASCII fonts (`lv_font_montserrat_*`).

To localize the 480×480 touchscreen UI into **any target language** (e.g., Chinese, Japanese, Korean, German, French, Cyrillic, etc.), you must do **both** of the following:
1. **Include and bind a font covering your target character set** (otherwise non-ASCII glyphs render as empty boxes `□`).
2. **Translate the hardcoded English strings in the UI source files** (otherwise the screen stays English even after adding the font).

---

## Step 1: Generate & Register a Custom Font

The default `lv_font_montserrat_*` fonts only contain basic Latin/ASCII glyphs. If your target language uses accented letters, CJK characters, or other scripts:

1. Open the **[LVGL Font Converter](https://lvgl.io/tools/fontconverter)** (or use the `lv_font_conv` CLI) and select a `.ttf` / `.otf` font supporting your language (e.g. Noto Sans, Source Han Sans, etc.).
2. Generate the sizes used across the UI (`14`, `16`, `18`, `20`, `24`, `34` px, `4 bpp`), **including only the character subset you actually need** so the compiled firmware stays within the stock `4.50 MB` (`4,718,592` bytes) OTA partition limit.
3. Save the generated `.h` / `.c` files under `src/display/ui/default/eez/fonts/` (for example, `ui_font_custom.h` and `ui_font_custom.c`, declaring `ui_font_custom_14`, `ui_font_custom_16`, `ui_font_custom_18`, `ui_font_custom_20`, `ui_font_custom_24`, `ui_font_custom_34`).
4. Include the header in `src/display/ui/default/eez/fonts.h`:
   ```c
   extern const lv_font_t ui_font_montserrat_symbol;
   #include "fonts/ui_font_custom.h"
   ```

---

## Step 2: Bind the Font & Translate Strings

UI strings are split between the EEZ Studio layout (`screens.c`) and the C++ UI controllers. Update **both**:

| File | Responsibility | What to change |
|---|---|---|
| `src/display/ui/default/eez/screens.c` | Static labels, buttons (`Selected profile`, `Confirm`, etc.), **and font styles for dynamic text slots** | Replace `&lv_font_montserrat_XX` with `&ui_font_custom_XX` on every label that will show localized text; translate `lv_label_set_text_static(...)` strings |
| `src/display/ui/default/DefaultUI.cpp` | Live status text, brew phases (`BREW` / `INFUSION`), etc. | Translate dynamic strings |
| `src/display/ui/default/PrimusManualUI.cpp` | Manual pressure/flow profiling screen | `#include <display/ui/default/eez/fonts/ui_font_custom.h>`, switch label fonts to `&ui_font_custom_*`, and translate strings |
| `src/display/ui/default/PrimusSettingsUI.cpp` | Settings menu, cleaning modes, parameter popups | Switch label fonts to `&ui_font_custom_*` and translate strings |
| `src/display/ui/default/PrimusOverlayUI.cpp` | Boot notice, low-water alert, hardware fault popups | Switch label fonts to `&ui_font_custom_*` and translate strings |

### Example (Using Chinese as an Illustration)

In `src/display/ui/default/eez/screens.c`:
```c
// Before:
lv_obj_set_style_text_font(obj, &lv_font_montserrat_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "Selected profile");

// After (example in Chinese; replace with your target language):
lv_obj_set_style_text_font(obj, &ui_font_custom_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "当前曲线");
```

In `src/display/ui/default/DefaultUI.cpp`:
```cpp
// Example in Chinese (replace with your target language):
const char *phaseType = phase.phase == PhaseType::PHASE_TYPE_BREW ? "萃取" : "预浸泡";
```

![Localized screen example in simulator](docs/images/screen_localization_example.png)

---

## Step 3: Verify in Desktop Simulator Before Flashing

Test glyph coverage, line wrapping, and layout on macOS/Linux using the SDL2 desktop simulator (no hardware needed):

```bash
pio run -e primus-sim
./.pio/build/primus-sim/program
```

Once verified, compile the ESP32-S3 firmware and verify it fits inside the `4.50 MB` OTA slot:

```bash
pio run -e primus
```

---

## Common Pitfalls

- **Screen remains all English:** Strings in `screens.c` and `src/display/ui/default/*.cpp` were not translated (or only `web/` was modified).
- **Characters render as boxes (`□`):** The label text was translated, but the widget still uses `&lv_font_montserrat_*`, or those specific glyphs were omitted from your subset font.
- **Only a few labels are localized:** Static labels in `screens.c` were updated, while dynamic screens (`PrimusSettingsUI.cpp`, `PrimusManualUI.cpp`, `PrimusOverlayUI.cpp`) still contain English strings.
