# GaggiMate for WPM Primus (KD360X / KD360S)

**语言:** [English](README.md) | 简体中文 | [机载屏幕多语言指南](SCREEN_LOCALIZATION.zh-CN.md)

> [!IMPORTANT]
> **在进行编译、刷写或任何操作前，请务必完整、详细阅读本指南及文末安全免责声明！**

将开源意式咖啡机固件 [GaggiMate](https://github.com/jniebuhr/gaggimate) 移植到 **WPM Primus** 系列咖啡机（**KD360X** 齿轮泵 & **KD360S** 双振动泵），直接运行在原厂 **ESP32-S3 + 480×480 RGB 触摸屏** 上，**无需任何硬件改装**。

> **纯源码仓库说明：** 本仓库不分发任何预编译固件（`.bin`），也不包含任何厂商专有固件或逆向产物。请按照下方 [从源码编译](#-从源码编译) 步骤自行在本地编译。
>
> **上游基础：** [`jniebuhr/gaggimate`](https://github.com/jniebuhr/gaggimate)（机载屏幕保持原版英文 UI；WebUI 支持 GaggiMate 内置多国语言切换）。
>
> **声明：** 本项目为独立第三方开源适配项目，与 WPM / 原厂无任何隶属、授权或背书关系；`WPM`、`Primus`、`KD360S`/`KD360X` 仅用于说明适配机型。在编译或刷写前，请务必阅读 [免责声明、安全与法律说明](#-免责声明安全与法律说明)。

---

## ✨ 功能亮点

- **零硬件改装：** 直接运行在原厂 ESP32-S3 480×480 触屏表头上，自动识别 **KD360X**（齿轮泵）与 **KD360S**（双振动泵）。
- **无损双槽、随时还原：** 固件体积适配原厂双 OTA 槽位，不修改出厂校准数据，可一键切回原厂固件。
- **完整变压 / 变流曲线：** 支持 GaggiMate 多阶段压力、流速、温度曲线，实时记录粉饼阻力（Puck Resistance），支持导入 Decent `.tcl` 曲线。
- **蓝牙电子秤联动：** 支持 Acaia、Bookoo、Decent、Felicita、Timemore 等主流蓝牙秤，实现实时液重显示与称重自动停泵（Stop-at-Weight）。
- **可选拨杆与电子蒸汽：** 物理拨杆**默认禁用**（GaggiMate 自带压力/流速/水量/称重等自动条件跳转，无需手动拨杆控制），如需触感启停可在 `/settings/machine` 开启作为一键曲线启停杆（附屏幕 `Reset Paddle` 复位提醒）；支持触屏与机身实体按键打奶。
- **内置网页端与在线调参：** 内置完整 WebUI，支持曲线编辑、历史萃取分析、PID 与可选控流前馈在线调节（无需重新编译）、`/primus` 诊断页及 `/update` 本地刷写页。
- **核心安全保护：** 独立实时控制任务、待机状态泵阀硬锁、缺水与超温保护，并已屏蔽上游 GitHub 自动更新以防止误刷不兼容的官方固件。

---

## 🛠 从源码编译

### 环境准备

- **[PlatformIO](https://platformio.org/)**（`pio` 命令行工具或 VS Code PlatformIO 插件）
- **Node.js (v18+)** 与 `npm`（用于构建嵌入式 WebUI）
- **Python 3.10+**

### 编译命令

```bash
# 1. 构建并压缩嵌入 WebUI（首次编译或修改 web/ 后执行）
./scripts/build_webui.sh

# 2. 编译 Primus 固件
pio run -e primus
```

编译产物位于：

```text
.pio/build/primus/firmware.bin
```

> **体积检查：** WPM Primus 原厂 OTA 分区上限为 **`4.50 MB`（`4,718,592` 字节）**。标准 `primus` 编译产物约 `3.8 MB`，可直接刷入原厂槽位，无需改动分区表。

可选桌面 UI 模拟器（macOS / Linux，需安装 SDL2，WebUI 运行在 `http://localhost:8080/`）：

```bash
pio run -e primus-sim -t run
```

---

## 🚀 刷写与恢复原厂

### 方式一：网页 OTA 刷写（免拆机、双槽无损可逆 — 推荐）

WPM Primus 16 MB Flash 采用原厂**双 OTA 槽位布局**（`app0` = `4.50 MB`，`app1` = `4.50 MB`，`nvs` = `0x9000` / 20 KB）。通过网页 OTA 刷写会将 GaggiMate 写入备用槽位，原厂固件在另一槽位保持完好。

1. **首次从原厂固件刷入 GaggiMate：**
   - 在原厂固件中进入 OTA 升级页面，连接设备 Wi-Fi/热点后打开 `http://<设备IP>/update`。
   - 上传本地编译好的 `.pio/build/primus/firmware.bin`。
   - 等待进度条到 100% 自动重启即可，原厂固件完整保留在另一槽位。
2. **安全升级 GaggiMate（保留原厂槽位）：**
   - 打开 `http://<GaggiMate-IP>/update`。
   - 若检测到备用槽位为原厂固件，页面默认会阻止直接覆盖。
   - 点击 **“Switch Back to Stock Firmware & Reboot”** 切回原厂重启 → 进入原厂 `/update` 上传新版 GaggiMate `.bin`，系统会自动覆盖回 GaggiMate 槽位，原厂槽位完好无损。
3. **随时一键恢复原厂：**
   - 打开 `http://<GaggiMate-IP>/update`，点击 **“Switch Back to Stock Firmware & Reboot”** 即可直接启动回原厂固件。

### 方式二：串口线刷（`esptool`）

> **警告：拆开表头前务必拔掉咖啡机市电插头，且绝对不要执行 `esptool erase_flash`！**
> `0x9000` 处的 `nvs` 分区（20 KB）保存着每台机器独一无二的出厂压力/拨杆校准参数（`Calibration`）与机型信息（`MachineInfo`）。串口操作前务必先完整备份 16 MB Flash。

#### 拆开屏幕顶盖与串口接线（`PROG` 2×3 焊盘，仅限 3.3V 电平）

1. **务必先拔掉咖啡机市电插头**，并等待机身完全冷却。
2. 捏住顶部圆形屏幕盖，沿银色装饰环缝隙**轻轻旋转解锁**，随后**垂直轻轻向上提起**（注意内部连接排线与插头，切勿硬拉）。
3. 在屏幕背面主板上找到 **`PROG` 2×3 串口焊盘**，接入 **3.3V USB-TTL** 串口模块：

![Primus PROG 串口接线图](docs/serial_wiring.jpg)

| `PROG` 焊盘 | 接 USB-TTL（3.3V） | 说明 |
|---|---|---|
| **`GND`** | `GND` | 公共地线 |
| **`TXD`** | `RX` | 交叉连接（主板 TX → 串口模块 RX） |
| **`RXD`** | `TX` | 交叉连接（主板 RX → 串口模块 TX） |
| **`3V3`** | `3.3V` | **严禁接 5V！必须用 3.3V 供电** |
| **`BO`** | `GND` *（进下载模式时短接）* | 给 `3V3` 上电前先将 `BO`（GPIO0）短接到 `GND`，等 `esptool` 握手连上后即可松开 |
| **`EN`** | *（可选）* | 复位脚（短暂拉低到 `GND` 重启） |

> 提示：推荐使用 2×3 间距 2.54 mm 烧录夹/弹簧顶针，无需在主板上永久焊接排针。

```bash
PORT=/dev/cu.usbserial-XXXX

# 1. 完整 16 MB 备份 + 独立出厂 NVS 备份（强烈建议）
esptool.py --chip esp32s3 --port $PORT --baud 921600 read_flash 0x0 0x1000000 primus_backup_16mb.bin
esptool.py --chip esp32s3 --port $PORT --baud 921600 read_flash 0x9000 0x5000 primus_nvs_backup.bin

# 2A. 推荐 — 仅刷写固件本体（不碰 0x0 原厂 bootloader、不碰 0x8000 分区表、不碰 0x9000 NVS、不碰原厂槽）：
#     将 <槽位偏移> 替换为 /update 页面显示的 GaggiMate 槽位地址（如 0x490000 或 0x610000，以本机实际分区为准）
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  <槽位偏移> .pio/build/primus/firmware.bin

# 2B. 仅限救砖 / 全量重刷（注意：会覆盖 0x0 原厂 bootloader、0x8000 原厂分区表与 app0；
#     虽跳过 0x9000 NVS，但之后恢复原厂必须刷回第 1 步备份的 16 MB 完整镜像）
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0     .pio/build/primus/bootloader.bin \
  0x8000  .pio/build/primus/partitions.bin \
  0xe000  ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
  0x10000 .pio/build/primus/firmware.bin

# 3. 随时恢复完整出厂备份
esptool.py --chip esp32s3 --port $PORT --baud 921600 \
  --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 primus_backup_16mb.bin
```

---

## 📖 使用指南

### 1. 首次开机与配网
- 首次启动后，设备会发出配网热点 `GaggiMate`，使用手机或电脑连接并配置家庭 Wi-Fi。
- 连入家庭网络后，浏览器打开 `http://gaggimate.local/`（或屏幕 **Info** 页显示的 IP 地址）。
- **重要提示：** 请勿尝试刷入 GitHub 上游原版 GaggiMate 固件。本固件已屏蔽上游在线更新，后续升级请统一在 `/update` 手动上传本地编译的 `.bin`。

### 2. 机载触摸屏与可选拨杆
- **曲线萃取：** 在屏幕或网页选择曲线后直接点击屏幕启动。由于 GaggiMate 支持强大的多阶段自动条件跳转（按压力、流速、泵水量、蓝牙秤液重自动切段/停泵），日常无需手动拨杆控制压力。
- **物理拨杆（默认禁用）：** 拨杆默认处于关闭状态以防误触。如需实体启停手感，可在 `/settings/machine` 手动开启：向前推开约 25% 即可启动当前曲线，拉回 `<10%` 立即停止；若曲线按时间或称重自动结束后拨杆尚未归位，屏幕顶部会弹出 **`Reset Paddle`** 提示，复位后自动消失。
- **机载 Primus 设置（`Info` → `Primus`）：** 可直接在屏幕调节蒸汽档位（`1–7`）、休眠时间及查看基础硬件状态。
- **待机安全锁：** 处于 Standby 待机状态时，所有加热器、水泵与电磁阀在底层硬锁关闭，误碰拨杆或蒸汽按键均不动作。

### 3. 网页端页面说明
- **`/`（主页与曲线管理）：** 实时温度/压力/流速/粉饼阻力/电子秤曲线、历史萃取记录与曲线编辑器（支持导入 `.json` 与 Decent `.tcl`）。
- **`/settings/machine`（机器设置与全项在线调参）：** 集中管理所有 Primus 参数——咖啡锅炉/冲煮头温度 PID、萃取压力与控流 PID、可选 4 参数控流前馈（`a0..a3` 默认全为 `0`，即禁用并走纯 PID）、响应时间、以及物理拨杆开关与实时 ADC 位置条。
- **`/primus`（只读诊断页）：** 查看串口/传感器实时遥测状态与**只读出厂 NVS 状态**。
- **`/update`（本地 OTA 与槽位管理）：** 查看当前/备用槽位、手动上传 `.bin`、一键切换回原厂固件。

### 4. 蓝牙电子秤
- 在网页端 **Settings → Bluetooth** 中搜索并绑定你的蓝牙秤（Acaia、Bookoo、Decent、Felicita、Timemore 等），即可启用实时液重、出液流速与称重自动停泵。

---

## 🎛 PID 与控流前馈调参指南

内置默认参数沿用原厂 PID 设定；如果你希望在自己的机器上获得更高的温控、压控或控流精度，可以按需自行微调。**所有 PID 与前馈参数点击保存后均实时生效（无需重启）**，并保存在 LittleFS 中。

### 调参入口
- **所有 PID 与前馈参数（温度、压力、流速、前馈）：** 网页端 `/settings/machine`
- **实时遥测与硬件只读诊断：** 网页端 `/primus`

### 三个参数的作用

| 参数 | 作用 | 偏小表现 | 偏大表现 |
|---|---|---|---|
| **`Kp`（比例）** | 决定当前误差的响应速度 | 爬坡慢、跟不上目标 | 冲过头（过冲）并快速震荡 |
| **`Ki`（积分）** | 消除稳态静差 | 长期差一点上不到目标 | 积分过冲与缓慢周期摆动 |
| **`Kd`（微分）** | 快速变化时的超前刹车 | 阶段切换瞬间刹不住过冲 | 放大传感器噪声，输出发抖 |

---

### 1. 温度 PID（咖啡锅炉 & 冲煮头 — `/settings/machine`）
- **何时调整：** 仅当待机水温波动超过 `±1°C` 或预热/萃后明显过冲时微调。
- **调整方法：**
  - 温度属于慢响应热惯性环路，每次只做 **10–20% 小幅调整**，并静置观察 **3–5 分钟**。
  - **预热后过冲：** 适当减小 `Kp` 或 `Ki`，或略增 `Kd`。
  - **始终差 1–2°C 上不去：** 略增 `Ki`。
  - **围绕目标 ±2°C 缓慢起伏：** 先减小 `Ki`，再减小 `Kp`。

### 2. 压力 PID（`/settings/machine`）
- **何时调整：** 恒压或斜坡降压曲线出现爬坡迟钝、峰值过冲或稳态波动时。
- **调整方法：**
  1. **先排查预浸泡充水流速：** 如果刚充水填满水隙时压力冲爆超过 `2 bar`，请先在曲线里降低第一段充水流速（双振动泵 KD360S 建议 `3.0–3.5 ml/s`），不要急着动 PID。
  2. **先调 `Kp`：** 逐步提高至压力爬坡干脆且略微过冲，然后回退约 20%。
  3. **再调 `Ki`：** 若稳态压力始终低 `0.3–0.5 bar` 则略增 `Ki`；若压力缓慢波浪起伏则减小 `Ki`。
  4. **最后调 `Kd`：** 保持较小值（通常为 `0` 或微调），仅在尖峰过冲时少量增加。

### 3. 控流 PID（`/settings/machine`）
- **零成本测试法：** 不装手柄跑一条 0 bar 空放水阶梯流速曲线（例如 `1.5 → 3.0 → 5.0 → 8.0 ml/s`，每档 7 秒），直接在历史曲线里看贴合度，完全不浪费咖啡豆。
- **调整方法：**
  1. **先定 `Kp`：** 调到阶跃切换够快且刚出现轻微过冲，再回退 20–30%。
  2. **再定 `Ki`：** 使稳态流速在 `1–2 秒` 内贴合目标且不缓慢摆动。
  3. **后补 `Kd`：** 仅在阶跃切换仍过冲时少量增加；若水泵声音发抖/锯齿增多则减小 `Kd`。

### 4. 可选 4 参数控流前馈（`a0..a3` — `/settings/machine`）

可在 `/settings/machine` 中启用泵控流前馈模型：

$$u_{\text{ff}}(Q, P) = a_0 + a_1 Q + a_2 P + a_3 Q P$$

- **默认状态：** 四个系数均为 `0`（禁用，自动回退纯 PID）。
- **单机标定方法：** 不同机型（齿轮泵 vs 双振动泵）乃至每台机器的水泵特性均有差异。如需启用，可在 **`/primus`** 诊断页获取实时的 `pump_duty%` 或导出最近一把的 CSV 数据，采集 0 bar 空放水阶梯流速与带压萃取的稳态 `(Q, P, pump_duty%)`，做多元线性回归求得 `(a0, a1, a2, a3)` 后填入 `/settings/machine`。
- **启用后注意：** 前馈会直接提供约 85–90% 的目标泵功率，**启用后通常应把控流 `Kp` 与 `Ki` 适当调低**，让 PID 只负责微调收尾，避免叠加过冲。

---

## 🌍 添加其他地区语言（网页端与机内屏幕）

### 1. 网页端（WebUI）
嵌入式网页端基于 [Lingui](https://lingui.dev/)，目前已内置 8 种语言（`en`、`de`、`it`、`fr`、`es`、`pt`、`ja`、`zh`）。如需新增其他语言（如韩语 `ko`、俄语 `ru` 等）：

1. 在 `web/src/i18n.js` 的 `LOCALES` 列表中注册新的语言代码（并同步添加到 `web/` 下的 Lingui 配置文件中）。
2. 将 `web/src/locales/en/messages.po` 复制到 `web/src/locales/<语言代码>/messages.po`，翻译其中的 `msgstr` 条目（或在 `web/` 目录执行 `npm run i18n:extract` 同步词条）。
3. 重新打包网页资源并编译固件：
   ```bash
   ./scripts/build_webui.sh && pio run -e primus
   ```

### 2. 机内 480×480 圆屏界面（LVGL）
公开版默认仅使用 LVGL 内置英文 Montserrat 字体（固件约 `3.8 MB`）。如需在机内屏幕显示中文、日文、韩文、西里尔文或带重音符号的拉丁字符：

1. **生成精简子集字库：** 使用 [`lv_font_conv`](https://github.com/lvgl/lv_font_conv)（或在线 [LVGL Font Converter](https://lvgl.io/tools/fontconverter)）生成 **2–4 bpp** 的 LVGL C 字库，**仅包含实际用到的界面字符与常用曲线名字符**；将生成的 `.c` 字库放到 `src/display/ui/default/eez/fonts/`，并在 `src/display/ui/default/eez/fonts.h` 中用 `LV_FONT_DECLARE(...)` 声明。
2. **绑定字体并翻译文本：** 为对应 LVGL 标签（或默认主题字体）设置自定义字库，并翻译 `src/display/ui/default/` 下的文案（`DefaultUI.cpp`、`PrimusSettingsUI.cpp`、`PrimusManualUI.cpp`、`PrimusOverlayUI.cpp`）。
3. **注意 `4.50 MB` 原厂 OTA 分区上限：** 完整全量中日韩字库很容易撑爆原厂 `4.50 MB`（`4,718,592` 字节）OTA 槽位，务必裁剪字库子集，并在刷机前确认 `.pio/build/primus/firmware.bin` 体积小于 `4.50 MB`。

> **地区电网频率说明：** 蒸汽脉冲时间已自动读取原厂 NVS 中的 `MachineInfo/GlobalRegion`（50 Hz 地区 `3C/DE/RU` 为 `70 ms`，60 Hz 韩国 `KR` 为 `90 ms`），硬件控制层无需按地区手动修改。

---

## ⚠️ 已知局限性

- **机内屏幕仅支持英文（无中文字库）：** 为控制 Flash 占用并与上游保持低冲突，480×480 圆屏界面仅使用 LVGL 内置英文 Montserrat 字体，**不包含中文字库**（网页端沿用上游 GaggiMate 的语言支持）。
- **仅开源源码（不提供预编译固件 / 禁用上游 OTA）：** 本仓库不分发编译好的 `.bin` 文件，需通过 PlatformIO 自行编译（`pio run -e primus`）。同时已刻意屏蔽上游 GaggiMate GitHub OTA，防止误刷官方固件导致 Primus 硬件无法驱动。
- **无屏幕端 Wi-Fi 配网界面：** Wi-Fi 配网通过 GaggiMate 标准热点 / 网页端（`/settings`）完成；底层强制 `WiFi.persistent(false)`，避免写入占用紧张的原厂 20 KB NVS 分区。
- **1% 整数占空比分辨率与流量计启动延迟：** Primus 功率板串口协议仅支持 `0–100%` 整数占空比（`tx[33]`），双振动泵 KD360S 稳态控压的物理精度极限约为 `±0.1–0.2 bar`；叶轮流量计在静止/闷蒸后重新起步存在约 `1.0–1.5 s` 的启流与采样窗口延迟。
- **机型实测覆盖范围：** 真机萃取、双闭环 PID 与手动模式主要在 **WPM Primus KD360S**（双振动泵版）上完成了充分实测；**KD360X**（齿轮泵版）按协议与参数适配（含主泵热水 `TX[22]=2, TX[33]=170` 与 `TX[22]=3` 萃取模式），实机验证有限——尤其是 KD360X 物理水箱缺水检测（因 `RX[22]` 承载 `'@'`/`'A'`/`'Z'` 标志，目前主要依赖干转兜底保护）、`TX[21]` 对应负载、以及齿轮泵 P-Q 特性与预测刹车参数均未在 KD360X 真机上验证，首次开机请谨慎核对各项传感器与限幅。
- **功率板串口协议中仍有未识别 / 未完全确认字段：** 由于 Primus 功率板通信协议（及功率板 MCU 固件）无官方文档，以下原始字节目前尚未完全解析或仅部分验证：
  - **RX（功率板 → 屏幕）：** `RX[6]`、`RX[13..16]`、数字输入标志位 `RX[19..21]`（以及 KD360X 上 `RX[22]` 的 `'@'`/`'A'`/`'Z'` 板卡标志）、故障掩码 `RX[3..4]` 中 `0x070F` 之外的其余位，以及部分非常规 `RX[2]` 状态码。
  - **TX（屏幕 → 功率板）：** `TX[4]`、`TX[25..26]`（当前固定发 `0`）、KD360X 功率板内部对 `TX[22]=2` 与 `TX[22]=3` 的具体标度差异，以及 `TX[20..21]`。
  - 上述未明字段在不同生产批次或硬件版本上可能存在差异。
- **变温萃取受锅炉热容限制：** 咖啡锅炉没有独立的冷水混合阀，单把萃取内的降温依靠切断加热管 + 进冷水自然降温（30 秒内实际自然降幅约 `1.5–3°C`）。
- **手动模式说明：** 圆屏 `Manual` 模式支持触控外环与物理拨杆 `0.1` 步进变压（`0–9 bar`）/ 变流（`0–8 ml/s`），萃取记录会自动保存进历史记录（`Manual Pressure` / `Manual Flow`），但不会自动将手动萃取转化为可复用的预设曲线。

---

## ⚠️ 免责声明、安全与法律说明

### 硬件与安全警示

意式咖啡机内部涉及 **市电高压（110–240 V AC）、高压热水（最高 12+ bar）与过热蒸汽（最高 200°C+）**。

- 本软件按 **“现状”（"AS IS"）** 提供，不附带任何明示或暗示的担保。**自行编译、刷写及运行第三方固件的一切风险与后果均由使用者自行承担。**
- **协议未完全解析风险：** 由于功率板通信协议无官方文档，部分原始字段（例如回传帧中的个别未明/保留字节，如 `RX[20..21]` 等）目前仍无法完全确认其确切含义，且不同生产批次或硬件版本之间可能存在未知差异，可能带来潜在使用风险——**刷入与使用后果自负**。
- 刷写第三方固件可能导致官方保修失效。
- 刷写前请务必做好 16 MB 完整 Flash 与 `0x9000` NVS 备份；加热或萃取时切勿无人看管；首次启动请务必确认温控截止、压力读数、缺水检测与待机断电保护工作正常。
- 作者及贡献者不对因使用或误用本固件导致的任何人身伤害（包括烫伤或触电）、财产损失或硬件损坏承担任何责任。

### 法律与合规声明

- 本项目为社区独立开发的**清洁室互操作（Clean-Room Interoperability）**项目，**与 WPM（惠家）或上游 GaggiMate 官方项目无任何隶属、授权或背书关系**。
- **非商业与分发警示：** 本开源移植项目**仅限个人学习与非商业用途，严禁任何商业使用、倒卖或收费刷机**。请勿随意编译并向他人分发固件镜像——**任何擅自编译及分发者须自行承担由此引发的一切安全与法律后果**。
- 原厂 WPM Primus 固件受制造商版权保护。本仓库**不分发**任何原厂专有固件二进制、资源文件、逆向导出物或泄露源码。
- 为实现软硬件互操作性（Interoperability）而进行的接口研究在多个主流司法辖区均受到普遍认可（例如美国 *Sega v. Accolade* 案、欧盟软件指令 2009/24/EC）。该设备出厂未启用安全启动（Secure Boot）及 Flash 加密，本项目未绕过任何技术保护措施或 DRM。本声明仅供参考，不构成法律意见。
- 本仓库**刻意不公开**可能带来未授权访问或安全绕过风险的运维机密（例如原厂工程菜单解锁码或出厂硬编码测试 Wi-Fi 凭据）。
- 如权利人认为本仓库内容存在任何关切，请提交 Issue，我们将及时妥善处理。

### 开源协议

遵循与上游 [GaggiMate](https://github.com/jniebuhr/gaggimate) 相同的开源协议（详见 [LICENSE](LICENSE)）。所有第三方商标与原厂固件归各自权利人所有。
