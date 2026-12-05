# GU440 图片更新

适用于实测样机 **VUSION 2.2 BWR GU440 R2.0 / RFRTx023J**。画面为 104 × 212 竖版，黑、红各占 2,756 B，总计 5,512 B，每行 13 B。最高位对应左侧像素。

## 构建和首次上板

| 组件 | 构建方式 | 输出 |
| --- | --- | --- |
| CC2510 价签 | 在 `cc2510/` 用 GNU Make、SDCC 4.0.0 和 Python 3 执行 `make NFC=1 LOWPOWER=1` | `build-nfc-lowpower-5000ms/receiver.hex` |
| CC2510 价签，含 OTA | 在同一目录执行 `make NFC=1 LOWPOWER=1 OTA=1` | `build-nfc-lowpower-5000ms-ota/receiver.hex` |
| nRF51822 发送端 | 在 `nrf51822/` 用 GNU Make、ARM GNU Toolchain 执行 `make` | `sender.hex` |
| Android App | 按 [Android 构建说明](android/README.md)执行 `build.ps1` | `epaper-image-nfc.apk` |

Windows 上的 C 固件可在 WSL 里构建。用适配 CC2510 调试接口的烧录器初次安装价签固件，nRF51822 用 CMSIS-DAP/SWD 烧录。先核实 [板侧焊盘与供电](../../分析图/RFRTx023J_焊盘与排线追线.html)，读回并保存片内和外置 Flash。全片擦除会丢掉原厂固件、当前图元数据和片内保留区，备份后再决定是否擦除。已有兼容镜像时按分区保留当前图和保留页。首次装好后先用普通图片测试。 [实验用 C3 烧录桥](../../tools/esp32-c3-bridge/README.md) · [价签 Flash 分区](cc2510/README.md) · [TI 烧录接口](https://www.ti.com/lit/ug/swra124/swra124.pdf)

## 电脑无线推图

用 DAPLink 接到 nRF51822 的 SWD 和供电，给价签单独供电。Windows 安装带 Tcl/Tk 的 Python，用 [Launch-GU440.cmd](host/Launch-GU440.cmd) 启动。首次启动会安装 [Python 依赖](host/requirements.txt)。打开图片后可拖动和缩放，选择黑白、黑白红、抖动灰度或抖动灰度加红，再点「更新价签」等待刷完。可以读取同一价签的历史列表并切换旧图。

```powershell
.\host\Launch-GU440.cmd pack '..\..\docs\assets\test-pattern.png' 'pattern.epd' --mode tricolor --preview 'preview.png'
.\host\Launch-GU440.cmd push 'pattern.epd'
.\host\Launch-GU440.cmd history
.\host\Launch-GU440.cmd restore 1
```

后台通过 CMSIS-DAP 把图像装入发送器的 RAM，触发 nRF51822 与 CC2510 间的 2402 MHz GFSK 传输。首次握手为价签预留最长约 12 秒，分包用 CRC16、ACK 和重传，整图另校验。灰度由黑白像素疏密表现，仍使用两块 1-bit 位平面。

## Android NFC

App 前台使用 NFC Reader Mode。选「写入价签」「读回图片」或历史操作后保持手机贴近，等待下一次唤醒和传输完成。图片写入后价签自行刷新。退出 App 后，系统仍可扫描 NTAG EEPROM 中已有的 NDEF URI。

传图走 NTAG 的 64 B SRAM 透传和会话寄存器，图片由主控管理。普通扫码由手机系统分发，Android 与 iPhone 的提示文案可能不同。 [透传协议和 I²C 引脚](nfc/README.md)

## 存储与 OTA

新图逐块写入外置 NOR 的暂存槽，校验后才把当前图归档并把新图换入片内。可保留最近三张旧图。片内 `0x6000–0x7BFF` 存当前图，外置 NOR 的前 40 KiB 给暂存和历史。OTA 候选及回退镜像使用外置 `0x0A000–0x15FFF`。 [分区及恢复方式](cc2510/README.md)

首次使用 OTA 时，将包含安装器的有线镜像写入价签。发布的源码构建将 `0x07F0–0x07FF` 留空，使用下面的工具在本机生成设备独有的 16 字节密钥和单独的有线镜像。生成的密钥和镜像只用于自己的设备。写入前保留当前图、锁位和外置内容备份。

```powershell
$deviceDir = Join-Path $env:LOCALAPPDATA 'VusionImageTool'
New-Item -ItemType Directory -Force $deviceDir | Out-Null
$otaKey = Join-Path $deviceDir 'gu440-ota.key'
$wiredHex = Join-Path $deviceDir 'gu440-provisioned.hex'
$sourceHex = '.\cc2510\build-nfc-lowpower-5000ms-ota\receiver.hex'
# 先安装 host/requirements.txt 到用于构建的 Python。
py .\host\provision_ota.py $sourceHex --key-out $otaKey --wired-hex $wiredHex
```

烧入本机生成的有线镜像后，日常升级仍用源码构建的未配置镜像作输入，由上位机提取应用区并使用设备密钥生成认证帧。引导器仅安装应用区。新应用初始化确认后完成升级，未确认时恢复此前的应用。

```powershell
.\host\Launch-GU440.cmd firmware-status
.\host\Launch-GU440.cmd firmware-update $sourceHex --key-file $otaKey --confirm
```

[验证过的 OTA 安装与自动回退](功耗实测/2026-11-23/监听与OTA实测.md) · [功耗与操作波形](功耗实测/2026-11-23/无线推图与NFC功耗.md)

遇到 App 已确认写入、屏幕仍停在旧图时，先参考 [供电排障实录](../../docs/troubleshooting.md#nfc-读写正常屏幕不刷新)。
