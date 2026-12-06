# ESP32-C3 价签 USB 烧录器

这是 GU440 实验用烧录器的 USB CDC 源码。它保留串口读写、SPI NOR 只读备份及实验诊断通路。上位机脚本位于仓库的 `烧录工具/CC2510串口`。

## 接线

| ESP32-C3 | 价签 | 用途 |
| --- | --- | --- |
| GND | T1 | 共地 |
| GPIO3 | T2 | CC2510 DC |
| GPIO10 | T3 | CC2510 DD |
| GPIO6 | T5 | CC2510 RESET_N |
| 3V3 | T4 | 价签供电 |

不要占用 GPIO2 和 GPIO9：两者是 ESP32-C3 的 strapping 脚，上电电平决定启动模式，
而 T2(DC) 对地只有 3.2 kΩ，接成 GPIO2 会在启动瞬间被拉低，芯片进不了 SPI Boot。

价签使用原电池或独立的 3.3 V 电源，电源正极接 T4。移开原电池后再接独立电源。USB 插到 ESP32-C3 的原生 USB 口，编程器使用芯片内置的 USB Serial/JTAG CDC。

## 构建和使用

安装 PlatformIO Core。在本目录运行 `pio run`。构建固定使用 Espressif32 6.9.0、Arduino 框架及 ESP32-C3-DevKitM-1 配置。通过 `pio run -t upload --upload-port <port>` 将编程器写入 ESP32-C3。随后切换到上位机脚本所在目录，用系统识别的串口运行以下命令。示例使用 Windows 的 `COM4`。完成普通烧录前应保存价签现有镜像。

```powershell
py -m pip install pyserial
py cc2510_serial.py --port COM4 detect
py cc2510_serial.py --port COM4 read backup.bin
py cc2510_serial.py --port COM4 write receiver.hex --erase-target
py spi_nor_read.py --port COM4 jedec
py spi_nor_read.py --port COM4 read external-nor.bin
```

烧录器验证上位机发送的完整 32 KiB 镜像及其 SHA-256，收到单独的擦除确认后才擦除价签。写入后校验读回。SPI NOR 备份使用 JEDEC ID 检查目标，并由上位机比对两次读取。CC2510 的主 Flash 和外挂 SPI NOR 分别保存。

## 串口诊断

| 命令 | 用途 |
| --- | --- |
| `U` | 打开会话，响应 `USB CC2510 READY` |
| `I` / `R` / `P` | 识别、读出、分段传送并烧录 CC2510 主 Flash |
| `J` / `D` | 读取外置 NOR 的 JEDEC ID 或 W25X10CL 内容 |
| `X` / `T` | 读 RF 实验版在 XDATA 的诊断或逐包记录 |
| `H` / `L` | 向白灯实验固件发送亮灯或熄灯标记 |
| `M` | 被动采样 DC、DD 双路信号 2.8 s |
| `W` | 结束会话并发送旧脚本预期的 `STARTING WEB` 应答 |

本构建只有串口功能。`W` 应答是与历史上位机兼容的协议文本。逐包记录和白灯标记依赖对应的价签实验固件。

## 来源和许可证

CC 调试驱动来自 atc1441 的 ESP_CC_Flasher。本目录包含源码、适配改动及 GPL-3.0 许可证。适配改动包含 ESP32-C3 引脚设置、CC2510 读写和复位时序、USB CDC 命令和数据分块、擦除校验、诊断和只读 NOR 访问。[ESP_CC_Flasher 固定版本](https://github.com/atc1441/ESP_CC_Flasher/tree/3c1f7ed9dc659b50d3a6b2e970bf88dce6e9b8c9) · [许可证](LICENSE)
