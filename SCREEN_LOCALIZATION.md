# On-Device Screen Localization Guide / 机载屏幕多语言指南

[English](#english) | [简体中文](#简体中文)

---

<a id="english"></a>

## English

> **Why is the machine screen still all English after changing the WebUI language?**
>
> GaggiMate's embedded **WebUI** (`web/`) has a built-in multi-language switcher, whereas the **on-device touchscreen UI** (LVGL under `src/display/ui/default/`) has **no runtime i18n/translation layer** — all on-screen strings are hardcoded in C/C++ and rendered using Montserrat ASCII fonts (`lv_font_montserrat_*`).

To localize the 480×480 touchscreen UI into **any target language** (e.g., Chinese, Japanese, Korean, German, French, Cyrillic, etc.), you must do **both** of the following:
1. **Include and bind a font covering your target character set** (otherwise non-ASCII glyphs render as empty boxes `□`).
2. **Translate the hardcoded English strings in the UI source files** (otherwise the screen stays English even after adding the font).

### Step 1: Generate & Register a Custom Font

The default `lv_font_montserrat_*` fonts only contain basic Latin/ASCII glyphs. If your target language uses accented letters, CJK characters, or other scripts:

1. Open the **[LVGL Font Converter](https://lvgl.io/tools/fontconverter)** (or use the `lv_font_conv` CLI) and select a `.ttf` / `.otf` font supporting your language (e.g. Noto Sans, Source Han Sans, etc.).
2. Generate the sizes used across the UI (`14`, `16`, `18`, `20`, `24`, `34` px, `4 bpp`), **including only the character subset you actually need** so the compiled firmware stays within the stock `4.50 MB` (`4,718,592` bytes) OTA partition limit.
3. Save the generated `.h` / `.c` files under `src/display/ui/default/eez/fonts/` (for example, `ui_font_custom.h` and `ui_font_custom.c`, declaring `ui_font_custom_14`, `ui_font_custom_16`, `ui_font_custom_18`, `ui_font_custom_20`, `ui_font_custom_24`, `ui_font_custom_34`).
4. Include the header in `src/display/ui/default/eez/fonts.h`:
   ```c
   extern const lv_font_t ui_font_montserrat_symbol;
   #include "fonts/ui_font_custom.h"
   ```

### Step 2: Bind the Font & Translate Strings

UI strings are split between the EEZ Studio layout (`screens.c`) and the C++ UI controllers. Update **both**:

| File | Responsibility | What to change |
|---|---|---|
| `src/display/ui/default/eez/screens.c` | Static labels, buttons (`Selected profile`, `Confirm`, etc.), **and font styles for dynamic text slots** | Replace `&lv_font_montserrat_XX` with `&ui_font_custom_XX` on every label that will show localized text; translate `lv_label_set_text_static(...)` strings |
| `src/display/ui/default/DefaultUI.cpp` | Live status text, brew phases (`BREW` / `INFUSION`), etc. | Translate dynamic strings |
| `src/display/ui/default/PrimusManualUI.cpp` | Manual pressure/flow profiling screen | `#include <display/ui/default/eez/fonts/ui_font_custom.h>`, switch label fonts to `&ui_font_custom_*`, and translate strings |
| `src/display/ui/default/PrimusSettingsUI.cpp` | Settings menu, cleaning modes, parameter popups | Switch label fonts to `&ui_font_custom_*` and translate strings |
| `src/display/ui/default/PrimusOverlayUI.cpp` | Boot notice, low-water alert, hardware fault popups | Switch label fonts to `&ui_font_custom_*` and translate strings |

#### Example (Using Chinese as an Illustration)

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

### Step 3: Verify in Desktop Simulator Before Flashing

Test glyph coverage, line wrapping, and layout on macOS/Linux using the SDL2 desktop simulator (no hardware needed):

```bash
pio run -e primus-sim
./.pio/build/primus-sim/program
```

Once verified, compile the ESP32-S3 firmware and verify it fits inside the `4.50 MB` OTA slot:

```bash
pio run -e primus
```

### Common Pitfalls

- **Screen remains all English:** Strings in `screens.c` and `src/display/ui/default/*.cpp` were not translated (or only `web/` was modified).
- **Characters render as boxes (`□`):** The label text was translated, but the widget still uses `&lv_font_montserrat_*`, or those specific glyphs were omitted from your subset font.
- **Only a few labels are localized:** Static labels in `screens.c` were updated, while dynamic screens (`PrimusSettingsUI.cpp`, `PrimusManualUI.cpp`, `PrimusOverlayUI.cpp`) still contain English strings.

---

<a id="简体中文"></a>

## 简体中文

> **为什么在网页端切换了语言，机器屏幕还是全英文？**
>
> GaggiMate 的**网页端（`web/`）**自带多语言切换，而**机载触摸屏 UI（`src/display/ui/default/` 下的 LVGL 代码）**没有运行时的 i18n 翻译层——屏幕上的所有文字都是硬编码在 C/C++ 代码里的英文，默认使用 Montserrat ASCII 字体（`lv_font_montserrat_*`）渲染。

要把 480×480 机内屏幕本地化成**任意目标语言**（例如中文、日文、韩文、德语、法语、西里尔文等），必须同时完成以下**两步**：
1. **加入并绑定包含目标字符集的字体**（否则非 ASCII 字符会显示成方块 `□`）。
2. **替换 UI 源码中硬编码的英文字符串**（否则就算加了字库，屏幕依然全英文）。

### 第一步：生成并注册自定义字库

系统默认的 `lv_font_montserrat_*` 仅包含基础拉丁字母/ASCII 字符。如果目标语言包含重音符号、中日韩文字或其他字符集：

1. 打开 **[LVGL Font Converter](https://lvgl.io/tools/fontconverter)**（或使用 `lv_font_conv` 命令行工具），选择支持目标语言的 `.ttf` / `.otf` 字体（如思源黑体 / Noto Sans 等）。
2. 生成界面用到的字号（`14`、`16`、`18`、`20`、`24`、`34` px，`4 bpp`），**建议只勾选实际用到的字符子集**，确保固件体积不超过原厂 `4.50 MB`（`4,718,592` 字节）的 OTA 分区限制。
3. 将生成的 `.h` / `.c` 文件放到 `src/display/ui/default/eez/fonts/` 目录（例如 `ui_font_custom.h` 和 `ui_font_custom.c`，声明 `ui_font_custom_14`、`16`、`18`、`20`、`24`、`34`）。
4. 在 `src/display/ui/default/eez/fonts.h` 中引入头文件：
   ```c
   extern const lv_font_t ui_font_montserrat_symbol;
   #include "fonts/ui_font_custom.h"
   ```

### 第二步：绑定字体并翻译文案

屏幕文案分布在 EEZ Studio 布局文件（`screens.c`）和各个 C++ 控制类中，**两者都需要修改**：

| 文件 | 负责内容 | 修改方式 |
|---|---|---|
| `src/display/ui/default/eez/screens.c` | 静态标签、按钮（如 `Selected profile`、`Confirm`），**以及动态文本槽位的字体样式** | 把需要本地化的控件字体从 `&lv_font_montserrat_XX` 改为 `&ui_font_custom_XX`；翻译 `lv_label_set_text_static(...)` 文案 |
| `src/display/ui/default/DefaultUI.cpp` | 实时状态文字、萃取阶段（`BREW` / `INFUSION`）等 | 替换动态字符串 |
| `src/display/ui/default/PrimusManualUI.cpp` | 手动变压/变流界面 | `#include <display/ui/default/eez/fonts/ui_font_custom.h>`，替换控件字体为 `&ui_font_custom_*` 并翻译文案 |
| `src/display/ui/default/PrimusSettingsUI.cpp` | 设置菜单、清洁模式、参数弹窗 | 替换控件字体为 `&ui_font_custom_*` 并翻译文案 |
| `src/display/ui/default/PrimusOverlayUI.cpp` | 开机提示、缺水报警、硬件故障弹窗 | 替换控件字体为 `&ui_font_custom_*` 并翻译文案 |

#### 示例（以中文为例）

在 `src/display/ui/default/eez/screens.c` 中：
```c
// 修改前：
lv_obj_set_style_text_font(obj, &lv_font_montserrat_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "Selected profile");

// 修改后（以中文为例，可替换为任意目标语言）：
lv_obj_set_style_text_font(obj, &ui_font_custom_18, LV_PART_MAIN | LV_STATE_DEFAULT);
lv_label_set_text_static(obj, "当前曲线");
```

在 `src/display/ui/default/DefaultUI.cpp` 中：
```cpp
// 以中文为例，可替换为任意目标语言：
const char *phaseType = phase.phase == PhaseType::PHASE_TYPE_BREW ? "萃取" : "预浸泡";
```

![模拟器中文渲染效果示例](docs/images/screen_localization_example.png)

### 第三步：烧录前先用桌面模拟器验证

可在 macOS / Linux 上使用 SDL2 桌面模拟器先检查字形是否齐全、排版是否换行溢出（无需连接硬件）：

```bash
pio run -e primus-sim
./.pio/build/primus-sim/program
```

确认无误后再编译 ESP32-S3 固件，并确认体积小于 `4.50 MB` OTA 槽位上限：

```bash
pio run -e primus
```

### 常见踩坑

- **进系统全英文：** `screens.c` 和 `src/display/ui/default/*.cpp` 里的文案没有修改（或只改了 `web/` 网页端）。
- **文字显示成方块（`□`）：** 文案已翻译成目标语言，但对应控件仍然绑定着 `&lv_font_montserrat_*`，或者子集字库漏掉了这几个字。
- **只有几个按钮变了、其他页面还是英文：** 只改了 `screens.c` 里的静态标签，而 `PrimusSettingsUI.cpp`、`PrimusManualUI.cpp`、`PrimusOverlayUI.cpp` 等动态界面还没改。
