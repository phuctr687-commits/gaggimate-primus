# On-Device Screen Localization Guide (Adding Chinese / Custom Languages)

> **Why is the machine screen still all English after switching the WebUI language?**
>
> GaggiMate's embedded **WebUI** (`web/`) has a built-in multi-language switcher, whereas the **on-device touchscreen UI** (LVGL under `src/display/ui/default/`) has **no runtime i18n/translation layer** — all on-screen strings are hardcoded in C/C++ and rendered using Montserrat ASCII fonts (`lv_font_montserrat_*`).

To display Chinese (or any non-ASCII language) on the 480×480 screen, you must do **both** of the following:
1. **Add and bind a font that contains the required glyphs** (otherwise non-ASCII characters render as empty boxes `□`).
2. **Replace the hardcoded English strings in the UI source files** (otherwise the screen remains English even with a CJK font included).

---

## Step 1: Generate & Register a CJK Font

The built-in `lv_font_montserrat_*` fonts only cover basic Latin/ASCII characters.

1. Use the official **[LVGL Font Converter](https://lvgl.io/tools/fontconverter)** (or `lv_font_conv` CLI) with a CJK `.ttf`/`.otf` font (e.g. Noto Sans SC / Source Han Sans).
2. Generate the exact font sizes used by the UI (`14`, `16`, `18`, `20`, `24`, `34` px, `4 bpp`) **only including the characters you actually use** (a full CJK charset will exceed the ESP32-S3 OTA partition limit of `4.50 MB`).
3. Save the generated header & source as:
   - `src/display/ui/default/eez/fonts/ui_font_zh.h`
   - `src/display/ui/default/eez/fonts/ui_font_zh.c`
4. Declare the fonts in `src/display/ui/default/eez/fonts.h`:
   ```c
   extern const lv_font_t ui_font_montserrat_symbol;
   #include "fonts/ui_font_zh.h"
   ```

---

## Step 2: Bind the Font & Translate Strings

Because strings live in both the EEZ-generated layout and the C++ controllers, update **both**:

| File | What it controls | What to change |
|---|---|---|
| `src/display/ui/default/eez/screens.c` | Static labels, buttons (`Selected profile`, `Confirm`, etc.), **and font styles for dynamic text slots** | Replace `&lv_font_montserrat_XX` with `&ui_font_zh_XX` on every label that will show localized text; translate static `lv_label_set_text_static(...)` strings |
| `src/display/ui/default/DefaultUI.cpp` | Live status text, brew phases (`BREW` / `INFUSION`), etc. | Translate dynamic strings (e.g. `"萃取"` / `"预浸泡"`) |
| `src/display/ui/default/PrimusManualUI.cpp` | Manual pressure/flow profiling screen | `#include <display/ui/default/eez/fonts/ui_font_zh.h>`, swap label fonts to `&ui_font_zh_*`, and translate strings |
| `src/display/ui/default/PrimusSettingsUI.cpp` | Settings menu, cleaning modes, parameter popups | Swap label fonts to `&ui_font_zh_*` and translate strings |
| `src/display/ui/default/PrimusOverlayUI.cpp` | Boot notice, low-water alert, hardware fault popups | Swap label fonts to `&ui_font_zh_*` and translate strings |

### Minimal Example (`screens.c` + `DefaultUI.cpp`)

In `src/display/ui/default/eez/screens.c`:
```c
// Before:
lv_obj_set_style_text_font(obj, &lv_font_montserrat_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "Selected profile");

// After:
lv_obj_set_style_text_font(obj, &ui_font_zh_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "当前曲线");
```

In `src/display/ui/default/DefaultUI.cpp`:
```cpp
const char *phaseType = phase.phase == PhaseType::PHASE_TYPE_BREW ? "萃取" : "预浸泡";
```

---

## Step 3: Verify in Desktop Simulator Before Flashing

Test your font coverage and text layout quickly on macOS/Linux using the SDL2 simulator (no hardware needed):

```bash
pio run -e primus-sim
./.pio/build/primus-sim/program
```

Once verified, build the firmware for the ESP32-S3 display head and check that it fits within the `4.50 MB` (`4,718,592` bytes) OTA slot:

```bash
pio run -e primus
```

---

## Common Pitfalls

- **Screen shows all English:** Strings in `screens.c` and `src/display/ui/default/*.cpp` were not translated (or only `web/` was modified).
- **Characters render as boxes (`□`):** The text is UTF-8 Chinese, but the LVGL label is still using `&lv_font_montserrat_*`, or the character was not included in your subset font in `ui_font_zh.c`.
- **Only some labels are translated:** Static labels in `screens.c` were changed, while dynamic screens (`PrimusSettingsUI.cpp`, `PrimusManualUI.cpp`, `PrimusOverlayUI.cpp`) still have English strings.
