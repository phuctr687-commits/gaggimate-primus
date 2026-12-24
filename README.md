# GaggiMate for WPM Primus (KD360X / KD360S)

**Language:** English | [简体中文](README.zh-CN.md)

> [!IMPORTANT]
> **PLEASE READ THIS ENTIRE GUIDE AND THE SAFETY DISCLAIMER CAREFULLY BEFORE BUILDING OR FLASHING THIS FIRMWARE.**

An open-source port of [GaggiMate](https://github.com/jniebuhr/gaggimate) for the **WPM Primus** espresso machine family (**KD360X** gear-pump & **KD360S** dual vibratory-pump), running directly on the stock **ESP32-S3 + 480×480 RGB touchscreen** display head with zero hardware modification.

> **Source-Only Repository:** This repository intentionally does **not** ship pre-compiled firmware binaries or any proprietary manufacturer firmware. Follow [Build from Source](#-build-from-source) below to compile your own `.bin` locally.
>
> **Upstream Base:** [`jniebuhr/gaggimate`](https://github.com/jniebuhr/gaggimate) (native English on-device UI; WebUI supports GaggiMate's built-in multi-language switcher).
>
> **Scope & Intent:** Independent third-party open-source interoperability project for repairability, customization, and ownership of hardware you personally own. Not affiliated with, authorized by, or endorsed by WPM or the original manufacturer; `WPM`, `Primus`, `KD360S`, and `KD360X` are used solely to identify compatible hardware models. Read [Disclaimer, Safety & Legal](#-disclaimer-safety--legal) before building or flashing.

---

## ✨ Features

- **Zero Hardware Modification:** Runs directly on the stock ESP32-S3 480×480 touchscreen head with automatic model detection for **KD360X** (gear pump) and **KD360S** (dual vibratory pump).
- **Non-Destructive & Reversible:** Fits inside the stock dual-slot OTA layout, leaves factory calibration untouched, and lets you switch back to the stock firmware in one click.
- **Pressure & Flow Profiling:** Full GaggiMate multi-phase pressure, flow, and temperature profiling, shot history with live puck resistance, and Decent `.tcl` profile import.
- **Bluetooth Scales:** Connects to popular BLE scales (Acaia, Bookoo, Decent, Felicita, Timemore, etc.) for live cup weight and stop-at-weight brewing.
- **Optional Paddle & Steam Support:** Physical paddle is **disabled by default** (GaggiMate automates transitions via pressure/flow/weight targets) and can be enabled in `/settings/machine` as a one-touch profile start/stop lever (with an on-screen `Reset Paddle` reminder); full touchscreen and physical-button steam control included.
- **WebUI & Live Tuning:** Embedded web interface for profile editing, shot analysis, live PID & optional flow feedforward tuning (no recompiling), `/primus` diagnostics, and `/update` local OTA management.
- **Built-In Safety:** Independent real-time control loop, standby heater/pump/valve lockout, water-tank & over-temperature cutoffs, and blocked upstream auto-OTA to prevent accidental flashing of incompatible firmware.

---

## 🛠 Build from Source

### Prerequisites

- **[PlatformIO](https://platformio.org/)** (`pio` CLI or VS Code PlatformIO extension)
- **Node.js (v18+)** and `npm` (for building the embedded WebUI bundle)
- **Python 3.10+**

### Build Steps

```bash
# 1. Build & gzip-embed the WebUI bundle (required once, or after any web/ edits)
./scripts/build_webui.sh

# 2. Compile the Primus firmware
pio run -e primus
```

The compiled binary is written to:

```text
.pio/build/primus/firmware.bin
```

> **Size Check:** The stock WPM Primus OTA partition is **`4.50 MB` (`4,718,592` bytes)**. A standard `primus` build is ~`3.8 MB` and fits comfortably inside the stock OTA slot without modifying the partition table.

Optional desktop UI simulator (macOS/Linux with SDL2, serves WebUI on `http://localhost:8080/`):

```bash
pio run -e primus-sim -t run
```

---

## 🚀 Installation & Reverting to Stock

### Method 1: Web OTA (No Disassembly, Dual-Slot Reversible — Recommended)

The stock WPM Primus 16 MB flash uses a **dual OTA slot layout** (`app0` = `4.50 MB`, `app1` = `4.50 MB`, `nvs` = `0x9000` / 20 KB). Flashing via Web OTA writes GaggiMate into the inactive slot while keeping your original stock firmware intact in the other slot.

1. **First-Time Install (from Stock Firmware):**
   - Enter the stock OTA update mode on your machine, connect to its Wi-Fi/AP, and open `http://<machine-ip>/update`.
   - Upload your locally compiled `.pio/build/primus/firmware.bin`.
   - Wait for the flash progress to reach 100% and reboot. Your stock firmware remains untouched in the other slot.
2. **Updating GaggiMate Safely (Preserving Stock Slot):**
   - Open `http://<gaggimate-ip>/update`.
   - If the inactive slot holds stock firmware, `/update` blocks direct overwrite by default.
   - Click **"Switch Back to Stock Firmware & Reboot"** → enter the stock `/update` page → upload your new GaggiMate `.bin`. It writes back over the GaggiMate slot while leaving the stock slot untouched.
3. **Reverting to Stock Anytime:**
   - Open `http://<gaggimate-ip>/update` and click **"Switch Back to Stock Firmware & Reboot"**.

### Method 2: Serial Flashing (`esptool`)

> **WARNING: Unplug the machine from AC mains before opening the display head, and NEVER run `esptool erase_flash`!**
> The `nvs` partition at `0x9000` (20 KB) holds your machine's unique factory pressure/paddle calibration (`Calibration`) and model ID (`MachineInfo`). Always back up the full 16 MB flash first.

#### Accessing the Serial Header (`PROG` 2×3, 3.3V Logic Only)

1. **Unplug the machine from AC mains** and let it cool completely.
2. **Grip and gently twist the top circular display cap** along the silver seam to unlock, then **lift it straight up gently** (watch the internal cables — do not pull forcefully).
3. Locate the **`PROG` 2×3 header** on the underside PCB and connect a **3.3V USB-TTL** adapter:

![Primus PROG Serial Wiring](docs/serial_wiring.jpg)

| `PROG` Pad | Connect To (3.3V USB-TTL) | Notes |
|---|---|---|
| **`GND`** | `GND` | Common ground |
| **`TXD`** | `RX` | Cross-connect (board TX → adapter RX) |
| **`RXD`** | `TX` | Cross-connect (board RX → adapter TX) |
| **`3V3`** | `3.3V` | **3.3V ONLY — NEVER connect 5V!** |
| **`BO`** | `GND` *(during boot)* | Hold `BO` (GPIO0) to `GND` before powering `3V3` to enter Download Mode, then release once `esptool` connects |
| **`EN`** | *(optional)* | Reset pin (pull briefly to `GND` to reboot) |

> Tip: Use a 2×3 2.54 mm pogo-pin clip or lightly tack jumper wires — no permanent soldering required.

```bash
PORT=/dev/cu.usbserial-XXXX

# 1. Full 16 MB backup + standalone factory NVS backup (strongly recommended)
esptool.py --chip esp32s3 --port $PORT --baud 921600 read_flash 0x0 0x1000000 primus_backup_16mb.bin
esptool.py --chip esp32s3 --port $PORT --baud 921600 read_flash 0x9000 0x5000 primus_nvs_backup.bin

# 2A. Recommended — App-only update (preserves stock bootloader 0x0, partition table 0x8000, NVS 0x9000 & stock slot):
#     Replace <SLOT_OFFSET> with your GaggiMate slot offset shown on /update (e.g. 0x490000 or 0x610000 depending on unit)
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  <SLOT_OFFSET> .pio/build/primus/firmware.bin

# 2B. Full-partition flash / recovery ONLY (WARNING: overwrites stock bootloader 0x0, partition table 0x8000 & app0;
#     skips 0x9000 NVS, but reverting to stock requires restoring your 16 MB backup from step 1)
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0     .pio/build/primus/bootloader.bin \
  0x8000  .pio/build/primus/partitions.bin \
  0xe000  ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
  0x10000 .pio/build/primus/firmware.bin

# 3. Restore full factory backup anytime
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 primus_backup_16mb.bin
```

---

## 📖 Usage Guide

### 1. First Boot & Wi-Fi Setup
- On first boot, GaggiMate starts a Wi-Fi setup AP (`GaggiMate`). Connect to it from your phone or laptop and configure your home Wi-Fi network.
- Once connected, open `http://gaggimate.local/` (or the IP shown on the screen's **Info** page).
- **Important:** Do **not** flash upstream GaggiMate binaries from GitHub releases. Upstream GitHub OTA is disabled in this firmware; always update via local `.bin` upload at `/update`.

### 2. On-Device Touchscreen & Optional Paddle
- **Brewing with Profiles:** Select a profile on screen or via WebUI and start brewing from the touchscreen. Because GaggiMate supports advanced automatic phase transitions (pressure, flow, pumped volume, and Bluetooth scale weight), manual paddle pressure control is unnecessary.
- **Physical Paddle (Disabled by Default):** The physical paddle is **disabled by default** to prevent accidental triggers. If you prefer a tactile start/stop lever, enable it in `/settings/machine`: pushing the paddle forward (~25%) starts the active profile, pulling it back (`<10%`) stops immediately, and if a shot finishes automatically while the paddle is still forward, an on-screen **`Reset Paddle`** banner reminds you to return it to idle.
- **Primus Settings (`Info` → `Primus`):** Adjust steam level (`1–7`), sleep timeout, and view basic Primus hardware status directly on the touchscreen.
- **Standby Safety:** In Standby mode, all heaters, pumps, and solenoids are locked OFF at the UART layer; accidental paddle or steam button presses are ignored.

### 3. WebUI Pages & Diagnostics
- **`/` (Dashboard & Profiles):** Live brew telemetry (temperature, pressure, flow, puck resistance, scale weight), shot history, and profile editor (supports importing `.json` and Decent `.tcl` profiles).
- **`/settings/machine` (Machine Settings & Live Tuning):**
  - All Primus controls in one place: coffee boiler & grouphead temperature PID, brew pressure & flow PID, optional 4-term **Flow Feedforward** (`a0..a3`, default `0` = disabled), reaction time, and physical paddle toggle with live ADC position bar.
- **`/primus` (Read-Only Diagnostics):**
  - Live UART/sensor telemetry monitor and **read-only factory NVS status inspector**.
- **`/update` (Local OTA & Slot Switcher):**
  - View active/inactive OTA slots, upload locally compiled `.bin` files, or switch back to the stock firmware slot in one click.

### 4. Bluetooth Scales
- Pair your Bluetooth scale (Acaia, Bookoo, Decent, Felicita, Timemore, etc.) under **Settings → Bluetooth** in the WebUI to enable live cup weight, liquid flow rate, and stop-at-weight profiles.

---

## 🎛 PID & Flow Feedforward Tuning

The built-in defaults follow the stock factory PID settings. If you want tighter temperature, pressure, or flow tracking accuracy on your machine, you can fine-tune them yourself. **All PID and feedforward changes take effect immediately on Save (no reboot required)** and are stored on LittleFS.

### Where to Tune
- **All PID & Feedforward Settings (Temperature, Pressure, Flow, Feedforward):** WebUI → `/settings/machine`
- **Live Telemetry & Hardware Diagnostics (Read-Only):** WebUI → `/primus`

### What Each Parameter Does

| Parameter | Role | Too Low | Too High |
|---|---|---|---|
| **`Kp` (Proportional)** | Reaction speed to current error | Sluggish ramp, lags behind target | Overshoot and fast oscillation |
| **`Ki` (Integral)** | Eliminates steady-state offset | Never quite reaches target | Windup overshoot and slow surging/hunting |
| **`Kd` (Derivative)** | Predictive braking on rapid changes | Overshoots on sudden steps/transitions | Amplifies sensor noise, jittery output |

---

### 1. Temperature PID (Coffee Boiler & Grouphead — `/settings/machine`)
- **When to tune:** Only if idle brew temperature drifts more than `±1°C` or overshoots significantly after warm-up/shots.
- **How to tune:**
  - Temperature is a slow thermal loop — make **small adjustments** (10–20% at a time) and wait **3–5 minutes** to observe steady-state behavior.
  - **Overshoots target after heating up:** Lower `Kp` or `Ki`, or slightly increase `Kd`.
  - **Stuck 1–2°C below setpoint:** Slightly increase `Ki`.
  - **Slow cycling ±2°C around setpoint:** Lower `Ki` first, then `Kp`.

### 2. Pressure PID (`/settings/machine`)
- **When to tune:** If pressure lags behind ramps, overshoots during high-pressure holds, or oscillates on flat pressure profiles (e.g., 9 bar flat or 6→3 bar decline).
- **How to tune:**
  1. **Check pre-infusion fill flow first:** If pressure spikes past `2 bar` right when the headspace fills, lower the **fill phase target flow** in your profile (e.g., `3.0–3.5 ml/s` on dual-pump KD360S) before changing PID.
  2. **Tune `Kp`:** Increase until pressure ramps cleanly to target with minimal overshoot; back off 20% if it rings.
  3. **Tune `Ki`:** Increase gently if steady pressure sits `0.3–0.5 bar` below target; decrease if pressure slowly waves up and down.
  4. **Tune `Kd`:** Keep low (often `0` or small values); increase slightly only to damp sharp pressure spikes.

### 3. Flow PID (`/settings/machine`)
- **How to test without wasting coffee:** Run an empty-portafilter 0 bar step-flow profile (e.g., `1.5 → 3.0 → 5.0 → 8.0 ml/s`, 7 s per step) and inspect the flow curve in Shot History.
- **How to tune:**
  1. **Tune `Kp` first:** Raise until step transitions respond quickly with slight overshoot, then back off ~20–30%.
  2. **Tune `Ki` next:** Adjust so steady flow locks onto target within `1–2 s` without slow surging.
  3. **Add `Kd` last:** Add small increments only if flow steps overshoot; lower `Kd` if the pump sounds rough or jittery.

### 4. Optional 4-Term Flow Feedforward (`a0..a3` — `/settings/machine`)

You can optionally configure a pump flow feedforward model:

$$u_{\text{ff}}(Q, P) = a_0 + a_1 Q + a_2 P + a_3 Q P$$

- **Default:** All four coefficients are `0` (disabled; falls back to pure PID).
- **Per-machine calibration:** Pump characteristics vary across models (gear pump vs. dual vibratory pump) and individual units. To calibrate your own machine, obtain `pump_duty%` together with `(Q, P)` from the **`/primus`** diagnostics page (live readout or last-shot CSV export) across 0 bar empty-water flow steps and pressurized shots, fit `(a0, a1, a2, a3)` via linear regression, and enter them in `/settings/machine`.
- **Tip when enabling feedforward:** Because feedforward supplies ~85–90% of the required pump duty immediately, **lower your flow `Kp` and `Ki`** compared to pure-PID settings so the feedback loop acts as a gentle trim rather than causing overshoot.

---

## 🌍 Adding Other Languages (WebUI & On-Screen UI)

### 1. WebUI (Browser Interface)
The embedded WebUI uses [Lingui](https://lingui.dev/) and already ships with 8 languages (`en`, `de`, `it`, `fr`, `es`, `pt`, `ja`, `zh`). To add another language (for example `ko` or `ru`):

1. Add the locale entry to `LOCALES` in `web/src/i18n.js` (and `locales` in the Lingui config under `web/`).
2. Copy `web/src/locales/en/messages.po` to `web/src/locales/<locale>/messages.po` and translate the `msgstr` strings (or run `cd web && npm run i18n:extract` to sync keys).
3. Rebuild the WebUI bundle and firmware:
   ```bash
   ./scripts/build_webui.sh && pio run -e primus
   ```

### 2. On-Screen 480×480 Display UI (LVGL)
The default build uses LVGL's built-in English Montserrat fonts only (~`3.8 MB` binary). If you want Chinese, Japanese, Korean, Cyrillic, or accented Latin characters on the round screen:

1. **Generate a subset LVGL font:** Use [`lv_font_conv`](https://github.com/lvgl/lv_font_conv) (or the online [LVGL Font Converter](https://lvgl.io/tools/fontconverter)) with **2–4 bpp** and include **only** the glyphs actually needed for UI labels and profile names. Place the generated `.c` font file under `src/display/ui/default/eez/fonts/` and declare it with `LV_FONT_DECLARE(...)` in `src/display/ui/default/eez/fonts.h`.
2. **Apply the font & translate labels:** Set the custom font on the relevant LVGL labels (or LVGL theme default font) and translate the strings in `src/display/ui/default/` (`DefaultUI.cpp`, `PrimusSettingsUI.cpp`, `PrimusManualUI.cpp`, `PrimusOverlayUI.cpp`).
3. **Check the `4.50 MB` stock OTA limit:** Full CJK fonts can exceed the `4.50 MB` (`4,718,592` bytes) stock OTA slot — always subset your font and verify `.pio/build/primus/firmware.bin` stays below `4.50 MB` before flashing.

> **Regional AC Frequency Note:** Steam pulse timing is already auto-detected from factory NVS `MachineInfo/GlobalRegion` (`70 ms` for 50 Hz `3C/DE/RU` units, `90 ms` for 60 Hz `KR` units) — no manual regional change is required for hardware control.

---

## ⚠️ Known Limitations

- **English-Only On-Screen UI (No CJK/Chinese Fonts):** To keep Flash usage lean and minimize upstream merge conflicts, the 480×480 round-screen UI uses LVGL's built-in English Montserrat fonts only — Chinese / CJK glyphs are **not** bundled on the display (the browser WebUI follows upstream GaggiMate's language support).
- **Source-Only (No Pre-Built Binaries / No Upstream OTA):** No compiled `.bin` releases are provided; you must build from source with PlatformIO (`pio run -e primus`). Upstream GaggiMate GitHub OTA is intentionally blocked so official releases cannot accidentally overwrite the Primus board firmware.
- **No On-Screen Wi-Fi Setup Page:** Wi-Fi credentials are configured via standard GaggiMate AP / WebUI (`/settings`). `WiFi.persistent(false)` is enforced so ESP-IDF never writes into the tight 20 KB factory NVS partition.
- **1% Integer Pump Duty Resolution & Flowmeter Lag:** The Primus power-board UART protocol accepts integer `0–100%` pump duty (`tx[33]`), which sets a physical steady-state pressure ripple floor of roughly `±0.1–0.2 bar` on vibratory-pump KD360S units. The impeller flowmeter also has ~`1.0–1.5 s` startup/breakaway lag from standstill.
- **Model Verification Coverage:** Real-hardware extraction, PID, and manual-mode testing have been conducted primarily on **WPM Primus KD360S** (dual vibratory pump). **KD360X** (gear pump) support is implemented from protocol/model parameters (including main-pump hot water `TX[22]=2, TX[33]=170` and `TX[22]=3` brew mode) with limited live-machine testing — in particular, KD360X physical water-tank empty detection (currently relying on dry-run protection because `RX[22]` carries `'@'`/`'A'`/`'Z'` flags), `TX[21]` auxiliary load mapping, and gear-pump P-Q / predictive-brake tuning have not been verified on a live KD360X unit. Verify carefully on first boot.
- **Undecoded / Unverified Power-Board UART Fields:** Because the Primus power-board protocol (and power-board MCU firmware) is undocumented, several raw frame fields remain undecoded or only partially verified:
  - **RX (Power Board → Display):** `RX[6]`, `RX[13..16]`, digital input flags `RX[19..21]` (and KD360X `RX[22]` board flags `'@'`/`'A'`/`'Z'`), plus unmapped bits outside `0x070F` in the fault bitmask `RX[3..4]` and uncommon `RX[2]` status codes.
  - **TX (Display → Power Board):** `TX[4]` and `TX[25..26]` (currently kept at `0`), internal power-board scaling differences between `TX[22]=2` and `TX[22]=3` on KD360X gear-pump boards, and `TX[20..21]` (replicated from stock behavior, exact internal actuator mapping across hardware revisions unverified).
  - Unrecognized fields may behave differently across production batches or board revisions.
- **Thermal Inertia in Temperature Profiling:** Because the brew boiler has no independent cold-water mixing valve, mid-shot temperature drops rely on cutting heater power plus incoming ambient water (~`1.5–3°C` natural drop over a 30 s shot).
- **Manual Mode:** The round-screen `Manual` mode supports 0.1-step pressure (`0–9 bar`) and flow (`0–8 ml/s`) control via touch arc or physical paddle and records shots into Shot History (`Manual Pressure` / `Manual Flow`), but does not automatically convert a manual shot into a reusable profile.

---

## ⚠️ Disclaimer, Safety & Legal

### Hardware & Safety Warning

Espresso machines operate with **mains AC high voltage (110–240 V), pressurized hot water (up to 12+ bar), and superheated steam (up to 200°C+)**.

- This software is provided **"AS IS"**, without warranty of any kind, express or implied. **Building, flashing, and operating third-party firmware is entirely at your own risk.**
- **Incomplete Protocol Coverage:** Because the power-board UART protocol is undocumented, certain raw telemetry/control bytes (for example, some fields in `RX[19..22]` such as `RX[20..21]`) are not fully decoded and their exact meaning across all hardware revisions is unknown. Unforeseen edge-case behavior or hardware-revision differences may exist — **flash and use entirely at your own risk.**
- Modifying firmware may void your manufacturer warranty.
- Always back up your full 16 MB flash and `0x9000` NVS partition before flashing, never leave the machine unattended while heating or brewing, and verify temperature cutoffs, pressure readings, water-level detection, and standby shutoff on first boot.
- The authors and contributors assume **no liability** for personal injury (including burns/scalding or electrical shock), property damage, or hardware failure resulting from the use or misuse of this firmware.

### Legal & Ethics

- This project is an independent, community-developed **clean-room interoperability** effort and is **not affiliated with, endorsed by, or supported by WPM (Welhome) or the upstream GaggiMate project**.
- **Non-Commercial & Redistribution Notice:** This open-source port is for **personal, non-commercial use only**. Commercial use, bundling, or paid flashing services are strictly prohibited. Do **not** compile and redistribute pre-built binaries casually — anyone who builds or distributes compiled firmware assumes **full and sole legal and safety liability** for all consequences.
- The stock WPM Primus firmware is **proprietary and copyrighted** by its manufacturer. This repository does **not** redistribute any proprietary firmware binaries, assets, reverse-engineering dumps, or leaked source code.
- Reverse engineering for interoperability is broadly recognized in major jurisdictions (e.g., US: *Sega v. Accolade*; EU: Software Directive 2009/24/EC). This device ships with secure boot and flash encryption disabled, so no technological protection measure or DRM is circumvented. This statement is for informational purposes only and does not constitute legal advice.
- This repository **deliberately does not publish** operational secrets that could enable unauthorized access or unsafe service bypasses (such as factory engineering-menu unlock codes or hardcoded factory Wi-Fi credentials).
- If you are a rightsholder and have any concerns regarding this repository, please open an issue and it will be addressed promptly.

### License

Licensed under the same license as upstream [GaggiMate](https://github.com/jniebuhr/gaggimate) (see [LICENSE](LICENSE)). Any third-party trademarks and firmware remain the property of their respective owners.
