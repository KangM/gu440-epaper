# VUSION 2.2 BWR GU440 R2.0 硬件分析

本机是 SES-imagotag **VUSION 2.2 BWR GU440 R2.0**，整机型号为 **EDG2-0220-A**，产品代码为 **R22S01**，电路板丝印为 **RFRTx023J**。主控是 **TI CC2510F32**，屏背标签和龙亭停产公告共同指向 **Pervasive Displays E2213JS0E1**。板上另有一颗顶标和封装均与 **Winbond W25X10CLUXIG** 吻合的外置闪存。

这台价签有两条用途不同的无线通路。CC2510 负责与基站通信的 2.4 GHz 通路，背面矩形线圈对应 13.56 MHz NFC。实机 NFC 版本字段与 **NTAG I²C Plus 1K（NT3H2111）** 一致，TagInfo 的 NXP 原厂签名校验未通过。**CC2510 已在原板上驱动 E2213JS0E1 完成黑、白、红三色全刷。** 单独复用裸屏还需要核对供电电压、偏压电路及排线与面板的针序。[NFC 实测摘要](NFC读取记录/实测摘要.md) · [资料索引](数据手册/VUSION_22_资料索引.md)

## 1. 型号及资料适用范围

| 对象 | 标识或特征 | 可用于核对 |
| --- | --- | --- |
| 本机实物 | GU440 R2.0、EDG2-0220-A、R22S01、2ACQM-EDG2-0220-A | 本机版本、外壳铭牌、屏背标签和 PCB 实际贴装。 |
| 2018 年 2 月原厂单型号规格 | R22S01，VUSION 2.2 BWR，2.4 GHz | 外形尺寸、显示区、工作温度、分页、电池、NFC 和无线标称规格。已从旧中文站原路径的快照恢复。[2 月版 PDF](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) |
| 2018 年 1 月原厂单型号规格 | R22S01，VUSION 2.2 BWR，2.4 GHz | 尺寸、屏幕、电池等与 2 月版相符。可用页面一栏在 1 月版为待定，2 月版明确为 4 页。[1 月版 PDF](<https://pricetags.ru/wp-content/uploads/2018/04/datasheet_ESL_VUSION_22BWR.pdf>) |
| VUSION 系列手册 | 第 2 页彩色 VUSION 2.2 条目列出 EDG2-0220-A，同页的黑白 VUSION 2.2 F 条目也使用该型号 | 彩色条目的标称电池容量、电压和唤醒参数。识别具体配屏要结合本机 BWR 字样及屏背标签。[系列手册 PDF](<https://fccid.io/2ACQM-EDG3-0420-A/User-Manual/User-Manual-6243434>) |
| FCC 编号变更 | 旧编号 **2ACQM-E00022**，旧型号 **022**。新编号 **2ACQM-EDG2-0220-A**，新型号 **EDG2-0220-A** | 厂商声明称这次申报中的硬件、元器件和无线电保持一致。标签样张写 **GL420**，原认证拆机照片里的样机显示 **2.2 BWY**，因此适合交叉核对认证和布局。实际配屏、料号后缀与贴装差异以本机实物为准。[编号变更声明，第 1 页](https://fccid.io/2ACQM-EDG2-0220-A/Letter/Declaration-4039759.pdf) · [本地 GL420 标签样张](<https://fccid.io/2ACQM-EDG2-0220-A/Label/Label-4039761>) · [原认证内部照片，第 1–3 页](<https://fccid.io/m/38feed53b6f78ed9f20d6d229e8895279afce93d35e2f694b7d28228c0dc4023.pdf>) |

单型号规格给出的机身尺寸为 **67.9 × 36.7 × 11.4 mm**，计算口径不含 LED 和 Easylock。屏幕为黑、白、红三色，**212 × 104 像素、111 dpi**，有效显示区 **48.6 × 23.8 mm**。有效区对角线换算约 **2.13 英寸**，与龙亭面板料号中的尺寸相符。**2.2** 是 VUSION 的整机产品名称。[R22S01 原厂规格](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) · 龙亭停产公告，第 2 页表 3

## 2. 电路板区域

[RFRTx023J 电路板双面实拍，标注 01 至 11](实拍图/正面点位分析.png)

下表沿用实拍总览的编号。测试盘、排线和 LED 的详细点位见更新后的双面追线图。[焊盘与排线追线图](分析图/RFRTx023J_焊盘与排线追线.html)

| 标注 | 区域 | 可见依据和待核实项 |
| --- | --- | --- |
| 01 | 主控 | 芯片顶标清楚可读 `CC2510 / F32`，对应 36 脚 QFN 无线 SoC。[芯片特写](实拍图/芯片.jpg) |
| 02 | 外置闪存 | 两次读到 JEDEC `EF 30 11`，确认 W25X10CL，128 KiB。P1.0 拉高后可用 P1.4 片选、P1.5 时钟、P1.6 MOSI、P1.7 MISO 读取。 |
| 03 | 屏幕排线座 | 黑色锁扣，照片可数出 24 个位置。排线间距、触点朝向和 1 脚方向需要在本机复核。 |
| 04 | 电子纸供电区 | F02/F03 接顶标 `FK` 器件的两个焊端，F15/F16 共网后接电感、电容及 `XDt` 器件。F21、F23 各经背面接至电容和顶标 `4` 的二极管。各节点的工作电压和极性待测。[FPC 实测手写图](实拍图/屏幕座走线分析.png) |
| 05 | 电池触点 | 两组弹片实测并联。每组的高弹片为正极，矮弹片为负极。电池正极直通 T4 和 CC2510 的第 2、10 脚。[电池仓极性](实拍图/壳子正负极.jpg) |
| 06 | 2.4 GHz 射频区 | 主控右侧相邻走线穿过多颗贴片元件再向板边延伸，与差分射频匹配网络布局吻合。具体器件值和末端天线结构待查。 |
| 07 | 时钟候选 | 有两个外形和布局类似时钟器件的封装。TI 参考设计给出 26 MHz 主晶体示例和可选的 32.768 kHz 低速晶体。图中两个位置与实际频率的对应关系待测。 |
| 08、09 | NFC | 背面左端是多匝矩形线圈。正面线圈引线附近的芯片顶标读作 `S21`。本机射频版本字段匹配 **NT3H2111**，厂商身份待核实。CC2510 已通过板载 I²C 读出 UID 和原 NDEF。[本机显微照片](实拍图/NFC.jpg) · [CC2510 读回记录](NFC读取记录/实测摘要.md) |
| 10 | 裸露焊盘 | T1–T5 已量通断和对地阻值。背面 3×3 为接地散热过孔。正面 2×3 为空置跨电源焊盘。无标签正面中排线座朝左，上排接 VBAT+，下排接 GND。排线座朝右的照片旋转了 180°，上排接 GND，下排接 VBAT+。[焊盘与排线追线图](分析图/RFRTx023J_焊盘与排线追线.html) |
| 11 | 屏边 LED | 白灯阳极与 RGB 共阳极同网，实测均接 `1GI` 升压器第 6 脚 VOUT。正面两颗 `TV` 分别下拉 G/R 和 B/白灯的阴极。[正面器件标注](分析图/RFRTx023J_焊盘与排线追线.html#led) · [背面 LED 测点](分析图/RFRTx023J_焊盘与排线追线.html#back) |

标注图用于定位。核对电池弹片、芯片丝印、排线针脚和背面焊盘时，应放大原始照片。[主板正面](实拍图/透光正面无标签遮挡.jpg) · [正面近照](实拍图/透光正面无标签遮挡.jpg) · [主板背面](实拍图/电路背面.jpg)

## 3. 主控、存储与调试信号

```mermaid
flowchart LR
    Cell["两颗 CR2450 并联"] --> Rail["VBAT+ 标称 3 V"]
    Rail --> MCU["CC2510F32"]
    Rail -.-> Bias["疑似屏幕偏压电路"]
    MCU -.-> NOR["外置 SPI NOR 候选"]
    MCU --> FPC["24 触点排线座"]
    Bias --> FPC
    FPC --> EPD["E2213JS0E1 电子纸"]
    MCU --> RF["2.4 GHz 射频通路"]
    Coil["背面 NFC 线圈"] -.-> NFC["NT3H2111 兼容 NFC"]
```

虚线表示有待追线的功能连接。方框图只表达功能关系。各引脚、电压和方向以器件手册及实测为准。

### CC2510F32

CC2510 集成增强型 8051、**32 KiB 片内程序 Flash、4 KiB SRAM**、2.4 GHz 收发器、DMA 和 AES-128 硬件模块。两路 USART 都可配置为 SPI。CC2510 的工作电源范围为 **2.0–3.6 V**，各 VDD 引脚要求同电压。该范围是主控芯片的规格。排线座上的每路电压要单独确认。[TI SWRS055G，第 1、6–9 页](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>)

| 芯片引脚 | 用途 | 追线依据 |
| --- | --- | --- |
| 15 `P2_1`、16 `P2_2`、31 `RESET_N` | 调试数据、调试时钟和低有效复位 | 实测分别通往 T3、T2、T5。识别为 `0x8104`。擦除后首读状态仍为 `0xB6`，经 NOP 刷新为 `0xB2`，独立回读与白灯镜像一致。 |
| 2、10 `DVDD` | 数字电源 | 两脚与 T4 均直通电池正极。 |
| 20 `XOSC_Q2`、21 `XOSC_Q1` | 主晶体振荡器 | 对照附近器件及负载网络。普通探头可能改变晶体负载，先追线再决定测点。 |
| 23 `RF_P`、24 `RF_N` | 差分射频端口 | 对照标注 06 和参考匹配电路。适合先做目视与断电追线。 |
| 裸露中心焊盘、30 `DCOUPL` | 中心焊盘接地，30 脚用于内部电源去耦 | 先确认板上地参考。`DCOUPL` 为内部约 1.8 V 稳压节点，禁止外部供电。 |

引脚编号以芯片顶视图为准。普通丝印方向和焊盘排布无法直接给出板级接口图。[TI 引脚图与典型外围图，第 26–27、35 页](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>) · [TI 调试接口说明 SWRA124](<https://www.ti.com/lit/ug/swra124/swra124.pdf>)

### T1–T5 断电实测

两颗电池和屏幕均已拆下，黑表笔接电池负极弹片，红表笔接各测点。表中的阻值是这一个表笔方向的在板读数。

| 点位 | 通断测得的网络 | 对地阻值 |
| --- | --- | --- |
| T1 | GND，电池负极 | 0.12 Ω |
| T2 | DC，CC2510 第 16 脚 `P2_2` | 3.2 kΩ |
| T3 | DD，CC2510 第 15 脚 `P2_1` | 22 MΩ |
| T4 | VBAT+，直通电池正极和第 2、10 脚，标称 +3 V | 13 MΩ |
| T5 | `RESET_N`，CC2510 第 31 脚及正面黑色贴片器件的上焊端 | 13 MΩ |

无标签正面排线座朝左，CC2510 的 1 脚圆点在左上。T1–T5 沿用旧图的物理焊盘编号。T2、T3、T5 的背面圆盘和补充测点均已标在图上。[正面实测标注](分析图/RFRTx023J_焊盘与排线追线.html#uncovered) · [背面实测标注](分析图/RFRTx023J_焊盘与排线追线.html#back) · [旧版 RFRTx023B 接线照](https://github.com/andrei-tatar/imagotag-hack/blob/master/pictures/pic_bottom.jpg)

### 外置 SPI NOR 候选

Winbond 手册第 46 页列出的 `1Hxxx / 0Gxxxx` 对应 **W25X10CLUXIG**，封装为 **2 × 3 mm USON-8**，容量 **1 Mbit（128 KiB）**，供电 **2.3–3.6 V**。按原厂封装顶视图，1 脚为 `/CS`，2 脚为 `DO`，4 脚为 GND，5 脚为 `DI`，6 脚为 CLK，8 脚为 VCC。确定 1 脚和电压后，可在原板运行时被动观察 `/CS`、CLK 和数据线。若这颗芯片确为 W25X10CL，手册给出的 JEDEC ID 为 `EF 30 11`。[Winbond Rev. G，第 4–5 页、§8.1.8、§11.1](<https://www.winbond.com/hq/product/code-storage-flash-memory/serial-nor-flash/?partNo=W25X10CL>)

按 **1 bit/像素** 紧凑打包，212 × 104 的一个像素平面是 **2,756 B**。假设用两个独立位平面编码三色，一幅整图合计 **5,512 B**，超过主控的 4 KiB SRAM。如果每行按 212 像素并对齐到字节，两平面占 **5,616 B**。四页同格式的紧凑原始数据约占 **21.5 KiB**。这个量级说明了分段传输或外置存储的设计动机。固件采用的打包方式、分页位置以及外置闪存里实际存了什么，仍需由总线流量或存储内容验证。[显示规格](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) · [TI 存储规格](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>)

## 4. 电子纸面板和供电

### E2213JS0E1 料号

屏背首行 `SE2213JS0E1` 按原厂命名可拆成 `S | E | 2 | 213 | JS0 | E | 1`。前导 `S` 在订货料号中省略，`213` 代表 2.13 英寸，`JS0` 是膜材代码，倒数第二位 `E` 是驱动类型代码。原厂停产公告第 2 页表 3 将 **E2213JS0E1** 列为 **2.13 英寸、BWR、带内置时序控制器（iTC）**，该条目的替代建议为联系销售。屏背实拍 · [龙亭型号命名规则](https://www.pervasivedisplays.com/product/model-name-explanation/) · 命名说明截图 · 停产公告

目前可查到 E1 的原厂停产公告和型号说明，完整电气规格书仍缺。本地 `1P227-00 Rev.02` 对应 **E2213JS0C1 / C2**，第 9 页有显示规格，第 15 页为控制和偏压方框图，第 16–17 页为该版本的针脚，第 18 页为参考电路。比对时可借用“逻辑信号、逻辑电源、偏压网络”这三类节点作为测量线索。E1 的引脚排列、接触面、VDD/VDDIO、电源顺序、BUSY 极性、初始化命令和刷新波形均需依据 E1 资料或本机捕获确认。[龙亭 C1/C2 规格书](<https://www.mouser.com/datasheet/2/1089/Pervasive_Displays_02_17_2021_1P227_00_02_E2213JS0-2025108.pdf>)

### 排线座逐脚通断

排线座朝右，从上往下编号 F01–F24。下表记录 RFRTx023J 板侧连通关系。主控针脚名按 TI 数据手册核对。[24 触点定位图](分析图/RFRTx023J_焊盘与排线追线.html#fpc) · [FPC 手写实测图](实拍图/屏幕座走线分析.png) · [CC2510 引脚表](<https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=26>)

| 焊脚 | 实测连接 | 焊脚 | 实测连接 |
| --- | --- | --- | --- |
| F01 | 空 | F13 | CC2510 第 11 脚 `P0_5` |
| F02 | `FK` 右上焊端及背面 F02 测点，蓝线 | F14 | CC2510 第 8 脚 `P0_3` |
| F03 | `FK` 左上焊端，红线 | F15 | 与 F16 相通 |
| F04 | 电容空焊盘 | F16 | 与 F15 相通，经背面接电感、电容及 `XDt` 器件等，黄色虚线 |
| F05 | 电容 | F17 | GND |
| F06 | 空 | F18 | 电容 |
| F07 | 空 | F19 | 空 |
| F08 | GND | F20 | 电容 |
| F09 | CC2510 第 36 脚 `P1_3` | F21 | 经背面接电容及顶标 `4` 的二极管，紫线 |
| F10 | CC2510 第 14 脚 `P2_0` | F22 | 电容 |
| F11 | CC2510 第 1 脚 `P1_2` | F23 | 经背面接另一组电容及顶标 `4` 的二极管，白线 |
| F12 | CC2510 第 6 脚 `P0_1` | F24 | 电容 |

顶标 `FK` 与 onsemi **MCH3478** 的顶标、三脚封装及位置相符。龙亭近型屏的参考电路也用它做电感升压开关。顶标 `XDt` 与 Nexperia **PMF170XP** 的 SOT323 封装和 `XD%` 印字相符，末位是制造地点代码。顶标 `4` 的三颗二极管带极性条和小点，**ROHM RB501V-40** 是候选，仍有同顶标的器件。[器件手册索引](数据手册/VUSION_22_资料索引.md#板上小器件) · [供电区显微照片](实拍图/小元件细节.jpg)

### 与 GL120 参考板对照

Andrei Tatar 在讨论中说明，他先从 PCB 反查屏幕电源、地、信号和空脚，再按尺寸和针序找吻合的屏。README 列出的 2.13 英寸匹配屏是 Good Display **GDEW0213Z16**，驱动为 **IL0373**。本机实物屏背标为 PDI **E2213JS0E1**。GL120 的照片可看到相近的板形和外围布局，板号为 **RFRTx023B**。他还给出了 CC2510 的端口表，并按该表编写了基于 USART0 的 SPI 和 GPIO 控制例程。[作者说明如何识别屏幕](https://github.com/andrei-tatar/imagotag-hack/issues/1#issuecomment-698200998) · [作者的端口表](https://github.com/andrei-tatar/imagotag-hack#cc2510-connections) · [拆板接线照片](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/pictures/pic_bottom.jpg) · [SPI 固件](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/firmware/src/display/epd.c#L58-L75)

GL120 端口表、其裸屏手册第 9–14 针与本机这六脚的通断结果一一对应，强力支持本机复用了同一套四线 SPI 屏幕接口。下表极性来自 GL120 手册和代码，本机仍可用原板波形复核。[GDEW0213Z16 手册，第 7–8 页](<https://www.e-paper-display.com/download_detail/downloadsId=437.html>) · [GL120 信号定义和极性](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/firmware/src/display/epd.c#L5-L33)

| 本机 FPC | 实测 CC2510 脚位 | GL120 功能 |
| --- | --- | --- |
| F09 | 36 `P1_3` | BUSY，低有效 |
| F10 | 14 `P2_0` | 屏幕 RESET，低有效 |
| F11 | 1 `P1_2` | D/C，低为命令、高为数据 |
| F12 | 6 `P0_1` | CS，低有效 |
| F13 | 11 `P0_5` | SCLK |
| F14 | 8 `P0_3` | SDI / MOSI |

- **电源位也有共同点。** GL120 屏幕手册的第 2、3 针为 GDR、RESE，与本机 F02/F03 接 `FK` 两个焊端的升压网络吻合。F08 实测接地，符合两份近型屏手册里用 BS 低电平选择四线 SPI 的接法。F15/F16 共网、F17 接地，也符合两份手册的电源位置。GL120 的第 4、6、7、19 针分别为 VGL、温度传感器时钟、数据和 VPP，本机 F04 只通到空电容焊盘，F06/F07/F19 实测为空。PDI C1/C2 同样将这四针列为 NC。E1 的偏压定义、电平和刷新时序仍需自己的资料或波形。[GL120 屏幕手册](<https://www.e-paper-display.com/download_detail/downloadsId=437.html>) · [PDI C1/C2 近型规格书](<https://www.mouser.com/datasheet/2/1089/Pervasive_Displays_02_17_2021_1P227_00_02_E2213JS0-2025108.pdf#page=16>)
- **主控外围可以按他的端口表追。** GL120 记录 `P0_0` 经 P 沟道 MOSFET 低有效开启屏供电，NFC 用 `P0_4/P0_6` 作 SDA/SCL，FD 到 `P1_1`，SPI 闪存用 `P1_4–P1_7`。本机的 NFC、闪存和屏供电控制网络可据此逐项核对。[GL120 引脚表](https://github.com/andrei-tatar/imagotag-hack#cc2510-connections)
- **仓库的刷屏代码是参考实现。** 当前提交的 `epd.c` 启用 152 × 296 的 2.6 英寸尺寸，104 × 212 定义和 `main.c` 中的 `epd_init()` 调用处于注释中。本机三色刷屏仍需核对 E1 控制器的参数、命令和时序。[屏幕尺寸和初始化例程](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/firmware/src/display/epd.c#L20-L24) · [主程序](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/firmware/src/main.c#L15-L26)

Loryuwu 的后续项目记载了 PDI `SE2xxxJS0E1` 三色屏，其 2.2 英寸样机照片标有 **GL140 R2.0、R22S01、EDG2-0220-A**，与本机的产品代码、硬件型号和版本一致。代码保留相同屏幕 GPIO，有 104 × 212 的 2.13 英寸配置，当前默认选择 2.66 英寸。该项目可作为 E1 初始化的近型参考，本机还没有运行验证。[样机标签照片](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/img/ESLs.jpg) · [作者的屏幕说明](https://github.com/andrei-tatar/imagotag-hack/issues/1#issuecomment-3558379668) · [屏幕配置](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/src/display/epd.h#L6-L38)

### 电池与刷新负载

两组电池触点已实测并联。单型号规格列出 **2 × CR2450**，系列手册给出 **标称 3 V、1100 mAh、15 秒唤醒间隔**。正面 2×3 方盘跨 VBAT+ 与 GND，排布符合三处未装的并联滤波电容焊位。生产测试用途尚无记录。[电池仓实拍](实拍图/壳子正负极.jpg) · [R22S01 规格](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) · [VUSION 系列手册，第 2 页](<https://fccid.io/2ACQM-EDG3-0420-A/User-Manual/User-Manual-6243434>)

按 1100 mAh 全部可用、连续运行五年估算，平均电流约 **25 µA**。这个值是容量除以时间，测量时要分别观察深睡、唤醒、射频和刷屏。用低负担电流采样观察峰值与持续时间，并同时记录电池端电压，可以判断刷新是否导致供电下跌。原认证报告中送测样机连续发射最高 **28 mA**，其工况和样机只适合做量级对照。[系列手册](<https://fccid.io/2ACQM-EDG3-0420-A/User-Manual/User-Manual-6243434>) · [E00022 射频测试报告，第 3 页](https://fccid.io/2ACQM-E00022/Test-Report/Test-report-3791578.pdf)

2018 年 2 月的单型号规格列出 **10–40 °C**。系列手册第 4 页则分别列出 **BWR R1.2 为 10–40 °C、BWR R2.0 为 0–40 °C**。本机铭牌带 **R2.0**。在缺少 E1 电气资料和本机低温数据时，首轮刷新测量可先在室温进行，避免把版本差异和供电问题混在一起。[单型号规格](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) · [VUSION 系列手册，第 4 页](<https://fccid.io/2ACQM-EDG3-0420-A/User-Manual/User-Manual-6243434>)

## 5. 2.4 GHz 与 NFC

**2.4 GHz** 通路使用厂商的专有双向价签协议。规格表给出 **2.400–2.480 GHz、最大 EIRP ≤ 10 mW**，原 FCC 射频报告第 3–4 页给出 **11 个 MSK 信道**，中心频率覆盖 **2404–2479.25 MHz**。两组数值分别是产品工作频带和送测信道的中心频率。系列手册的 **最远 25 m** 是厂商系列指标，覆盖表现还受安装环境影响。产品规格列有 AES-128 和安全密钥交换，芯片手册也确认有 AES 硬件模块。具体的帧格式、入网和密钥交换流程没有从这些公开资料中确认。[单型号规格](<https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf>) · [系列手册，第 1 页](<https://fccid.io/2ACQM-EDG3-0420-A/User-Manual/User-Manual-6243434>) · [E00022 射频测试报告，第 3–4 页](https://fccid.io/2ACQM-E00022/Test-Report/Test-report-3791578.pdf)

自定义无线链路可用 ESP32-C3 接收网页的 HTTP 请求，经 SPI 驱动 CC2500，再由价签的 CC2510 接收。两端需匹配信道、调制、速率、同步字和包格式。ESP32-C3 的 Wi-Fi 发包接口使用 802.11 帧，和 CC2510 的射频格式不同。若使用另一块 CC2510 作网关射频端，也可以用 UART 接到 ESP32-C3。链路尚未实测。[CC2500 手册](<https://www.ti.com/lit/ds/symlink/cc2500.pdf>) · [TI 收发兼容表](<https://www.ti.com/lit/ug/swru187g/swru187g.pdf#page=4>) · [ESP-IDF 指南](<https://docs.espressif.com/projects/esp-idf/en/v5.2/esp32c3/>)

### LED 开关与升压器

本机实测白光 LED 的阳极与 RGB LED 的共阳极相连，两者均直通 `1GI`（TI **TPS61023DRLR**）第 6 脚 **VOUT**。两颗 `TV`（onsemi **NTZD3154N**）各含两路 N 沟道 MOSFET，实测四路独立下拉四个阴极。正面排线座朝左时，左上那颗控制 **G、R**，右下那颗控制 **B、白灯**。旧 RFRTx023B 送测板只装白灯，在相应区域只装了一颗六脚开关和白灯的串联器件。[本机两颗 TV 显微图](实拍图/2.4g相关.jpeg) · [正面器件与 LED 通道](分析图/RFRTx023J_焊盘与排线追线.html#led) · [onsemi 引脚图](<https://www.onsemi.com/pdf/datasheet/ntzd3154n-d.pdf#page=1>) · [旧板送测照片，第 2–3 页](<https://fccid.io/m/38feed53b6f78ed9f20d6d229e8895279afce93d35e2f694b7d28228c0dc4023.pdf#page=2>)

近型 GL140 项目给出的 RGB 控制端是 R `P1_5`、G `P1_7`、B `P1_6`，三脚同时用于 SPI 闪存。本机照片初步追到 G 的栅极支路朝 CC2510 第 32 脚 `P1_7`，B 的栅极支路朝背面的第 33 脚 `P1_6` 测点，和该表一致。R 的栅极与三路是否共用闪存线路都待通断核对。[GL140 项目的 GPIO 表](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/README.md#pinout-del-cc2510) · [本机背面实测标注](实拍图/背板点位分析.png) · [CC2510 引脚表](<https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=27>)

断电电阻档实测 **T2 / P2_2 / DC 到 1GI 第 2 脚 EN 为 1.00 kΩ**，**T3 / P2_1 / DD 到白灯 MOSFET 栅极焊盘为 4.7 kΩ**。这两组数是测点之间的在板读数，符合串电阻的控制支路。按升压器的高有效 EN 和白灯的 N 沟道低侧接法，白灯测试可用 `P2_2` 拉高开启共阳电源，再用 `P2_1` 拉高点亮白灯。点亮时的 VOUT 电压和时序待上电实测。[本机测点图](分析图/RFRTx023J_焊盘与排线追线.html#led) · [TI TPS61023 引脚表](<https://www.ti.com/lit/ds/symlink/tps61023.pdf#page=3>) · [onsemi 双 MOSFET 引脚图](<https://www.onsemi.com/pdf/datasheet/ntzd3154n-d.pdf#page=1>)

GL120 作者也记录了 `P2_2`（调试 DC）控制升压使能，`P2_1`（DD）控制白灯。README 把升压器写作 TPS61071，仓库讨论和 RFRTx023B 送测照片可见的 `AUH` 顶标则对应 TPS61070。[GL120 端口表](https://github.com/andrei-tatar/imagotag-hack#cc2510-connections) · [顶标讨论](https://github.com/andrei-tatar/imagotag-hack/issues/11) · [TI TPS61070/71 顶标表](<https://www.ti.com/lit/ds/symlink/tps61070.pdf#page=22>)

### 13.56 MHz NFC 与 S21 顶标

TagInfo 的 `IC INFO` 页将本机识别为 **NTAG I²C Plus 1K（NT3H2111）**、NFC Forum **Type 2 Tag**。当前两份导出对应 **2026-11-22 01:21:20** 的同一次完整扫描，TXT 与 XML 的内存页地址一致。[识别摘要](NFC读取记录/实测摘要.md)

| 项目 | 本机读卡结果 |
| --- | --- |
| 版本字段 | XML 给出的拆分字段依次为 `04 04 05 02 02 13 03`。厂商字段 `04`、I²C 子类型 `05`、容量码 `13` 等均匹配 NT3H2111 1K。导出列出了七个字段，原始响应中的固定头字节未单独记录。[NXP 数据手册，第 50 页表 22](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) |
| 原厂身份 | TagInfo 在版本详情中标记疑似非原厂，并报告签名无法用 NXP 公钥验证。导出中没有原始签名字节，现有记录只能确认 **NT3H2111 兼容的射频识别**，芯片来源待核实。[NXP 数据手册，第 39–40、50–51 页](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) |
| NDEF | 消息共 **30 B**，含一条指向 `nfc.imagotag.com` 的 HTTPS URI，消息内容与用户区转储逐字节匹配。CC 为 `E1 10 6D 0F`，声明 **872 B** 的 NDEF 容量，当前 NDEF 只读。TagInfo 另列出芯片配置为 **888 B 用户 EEPROM** 和 **64 B SRAM**。[NXP 数据手册，第 25–26 页](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) |
| 配置与会话 | 启动配置报告 NFC 侧配置寄存器写入锁定，I²C 侧可修改。会话中 SRAM 镜像和透传关闭，I²C 时钟延展开启，看门狗为 20 ms。会话的 EEPROM 写周期状态与 NDEF 访问权限是两个字段。[NXP 数据手册，第 29–33 页](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) |
| 扫描范围 | `FULL SCAN` 正常完成，共记录 **236 个页地址**，包含 `0x00–0xE9` 和 `0xEC–0xED`。其中 **222 个用户页** `0x04–0xE1` 各有 4 字节，共 **888 B**。静态锁定字节、动态锁定页、配置和会话寄存器也已导出。`0xEA–0xEB` 为手册定义的无效访问地址。PWD/PACK 的标准读回值被芯片屏蔽为零。[NXP 数据手册，第 13–15、37–39 页](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) |

原规格表将 13.56 MHz NFC 列在 `Active NFC` 一项，系列手册称为集成无源 NFC 标签。原 FCC 射频报告明确记载 E00022 送测样机的 NFC 芯片不主动产生射频。[主板背面](实拍图/电路背面.jpg) · [E00022 射频测试报告，第 3 页](https://fccid.io/2ACQM-E00022/Test-Report/Test-report-3791578.pdf)

- **本机实拍。** RFRTx023J 线圈引线附近的小芯片顶标读作 `S21`。显微照片可以分辨底边三处焊端。其他边的完整焊端数、封装尺寸及天线脚连通性仍待核对。[NFC 显微照片](实拍图/NFC.jpg)
- **相同顶标的实机记录。** OpenVusion 在 **VUSION 2.6 BWR GU140 R2.0 / RFRTx024E** 的线圈附近记录了同样的 `S21` 顶标。同一台样机的 NFC 实读返回 `00 04 04 05 02 02 13 03`，对应 **NTAG I²C plus 1K**。[OpenVusion 拆机与捕获记录](https://github.com/H0nz4k/OpenVusion/blob/main/tools/HWSniff/docs/TAG_TECHNOLOGIES.md#nfc-structure-and-probable-nfc-ic)
- **相同硬件型号的实机记录。** 另一台 **VUSION 2.2 BWR GL340** 与本机同属 EDG2-0220-A，FCC ID 相同。机主上传的 NFC 扫描也包含上述版本响应。[GL340 实机记录](https://github.com/i12bp8/TagTinker/issues/51) · [原始扫描文本](https://github.com/user-attachments/files/31059962/Vusion.nfc.txt)
- **相近的 PCB 布局。** 公开 GL120 拆机的 **RFRTx023B** 与本机 **RFRTx023J** 在 NFC 区的外围布局相近。拆下芯片后的照片可见两条对边各三个焊盘，另外两边各一个，与 NXP 的 SOT902-3 封装图吻合。该拆机作者将 NFC 芯片识别为 NT3H2111。[GL120 拆机记录](https://github.com/andrei-tatar/imagotag-hack) · [RFRTx023B PCB 原图](https://github.com/andrei-tatar/imagotag-hack/blob/master/pictures/pic_bottom.jpg)

NXP 原厂手册第 6 页表 2 和 2018 年技术说明 TN00042 第 8 页表 4 均将 XQFN8 的 1K 版标为 `211`、2K 版标为 `221`。本机 `S21` 的订货料号仍待核实。数据手册第 8–9 页可对照 `LA/LB`、`VSS/VCC`、`SCL/SDA`、`FD` 与 `VOUT` 的封装位置，第 50 页表 22 可核对读卡返回的版本字段。[NXP 数据手册](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>) · [NXP TN00042，第 8 页](<https://www.nxp.com/docs/en/supporting-information/TN00042.pdf#page=8>) · [NXP 原厂来源](https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf)

本机录得的版本字段与两台对照样机一致。读卡时的电池状态和确切封装订货后缀仍待核实。

### CC2510 直连 NFC 的 I²C 实测

2026-11-22，测试固件使用 `P0_4` 为 SDA、`P0_6` 为 SCL，将 `P1_0` 拉高后两条 I²C 线均回到空闲高电平。以 7 位地址 `0x55` 按 16 B 块读取，`0x00` 的 UID、锁定位和 CC、`0x01–0x02` 的原 NDEF 均与手机扫描逐字节相符。SRAM 块 `0xF8` 也读通。测试未使用手机或 NFC 射频。FD 引脚及 `P1_0` 到 NFC 电源的实体连线仍未单独做通断测量。[串口实测](NFC读取记录/实测摘要.md) · [源码](firmware/nfc-read-test/nfc_read.c) · [GL120 引脚表本地原文](<https://github.com/andrei-tatar/imagotag-hack>) · [GL140 供电代码本地原文](<https://github.com/Loryuwu/CC2510-ESL>)

手机侧的 NDEF 为只读。原扫描的 `AUTH0=FF`、`PT_I2C=00` 与 NXP 手册的 I²C 用户区读写条件一致。基于现有读回与访问配置，CC2510 应可改写用户 EEPROM 中的 NDEF，手机再读取更新后的内容。此次仅执行读取，EEPROM 写入尚未验证。UID 由芯片出厂写入。I²C 块 `0x00` 含锁定位、CC，写该块还可改变 I²C 地址。[NXP 手册第 19、32–33 页](<https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf>)

后续通过 CC2510 将用户 EEPROM 的 NDEF URI 改为直播间 HTTPS 链接。写入涉及 I²C 块 `0x01–0x03`，先将 NDEF 长度置零，写完余下内容后提交新长度。逐块校验及 CC2510 复位后的独立读回均通过。UID、锁位、CC 和终止符后的字节读回一致。手机端能否自动打开 B 站 App 取决于系统对该 HTTPS 链接的处理。[NFC 写入实测](NFC读取记录/实测摘要.md)

同一标签在用户的 iPhone 上可通过 NFC 通知进入 B 站直播间。一加也识别到标签，点通知后打开网页。2026-11-22 请求 `live.bilibili.com/.well-known/assetlinks.json` 返回 404，Apple 的关联文件正常返回。ADB 在这台 Android 17 一加上确认 B 站 App `tv.danmaku.bili` 已声明可处理这个直播间长链，`live.bilibili.com` 在当前用户的支持链接设置里处于禁用状态。可以在 App 的「默认打开」设置中逐域启用。iPhone 的 NFC 后台读取只用首条 URI，支持 Universal Link，第三方自定义 scheme 不在支持范围内。[Android NFC 官方离线文档](<https://developer.android.com/develop/connectivity/nfc/nfc>) · [Android App Links 官方离线文档](<https://developer.android.com/training/app-links/verify-android-applinks>) · [Apple Core NFC 官方文档数据](<https://developer.apple.com/documentation/corenfc/adding-support-for-background-tag-reading>)

本机还验证过 B 站分享短链可跳往同一直播间。最终测试使用房间长链，避免依赖具体短链的有效期。

启用 `live.bilibili.com` 后，Android 17 一加的普通 `ACTION_VIEW` 可解析到 B 站。碰价签时 ColorOS 的 `com.android.nfc` 先发出标题为“检测到门禁卡”的通知。实机日志在 12:17:32 记录普通标签通知，通知点击动作是 `com.oplus.nfc.dispatch.TagDetectedNotification.ACTION_PROCESS_TAG`。用户随后实测点该通知可进入 B 站直播间。一加的通知文案与最终链接分发是两个步骤。iPhone 同一标签的通知直接显示哔哩哔哩和应用图标。两台手机都已验证可进入直播间。OPPO、一加有公开的支付宝“碰一下”专项适配，当前 ColorOS 的具体识别规则没有公开核实。[Android NFC 官方离线文档](<https://developer.android.com/develop/connectivity/nfc/nfc>)

## 6. 下一步实测

电池并联、T1–T5 和 F01–F24 的断电连通关系已记录。原装屏已通过四线 SPI 初始化与三色全刷，实测确认 `P0_0` 供电控制和 `P1_3` BUSY 均为低有效。下表是为裸屏单独复用保留的电气核对项。[24 触点板侧连接](分析图/RFRTx023J_焊盘与排线追线.html#fpc) · [原板刷新轨迹](firmware/epd-213/全刷实测.txt)

| 顺序 | 测量 | 判定依据 |
| --- | --- | --- |
| 1 | 记录 FPC 间距、接触面方向和面板标注的针序。装回原屏及电池，测板上 VDD、闪存 VCC 和 FPC 低压节点。 | 把板侧 F01–F24 的临时编号与实际面板针序对齐，记录静态电压。 |
| 2 | 用高阻示波器探头确认偏压候选节点的电压和极性，再对已验证电平的逻辑线接分析仪。触发并捕获完整的原厂刷新。 | 借助至少两次不同内容的刷新，区分逻辑供电、复位、时钟、数据、片选及忙信号。 |
| 3 | 根据已确认的屏幕供电和数字接口，评估外接主控，或保留原板偏压电路做接口验证。 | 上电前明确针序、各轨电压、时序和逻辑电平。外部驱动接入前核对原板驱动端的隔离。 |

通断测量在断电时进行。逻辑分析仪只接已确认属于其输入范围的信号。偏压电路可能存在高于电池电压或低于地电位的节点，应先用适当量程的示波器探头确认。外部接口电平按实测值匹配，禁止把 5 V 逻辑直接接到 CC2510 的 I/O。本机已刷入测试程序，捕获原厂刷新时序需使用仍运行原厂固件的对照板。[TI 数据手册，第 9、25 页](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>) · [TI 调试接口说明](<https://www.ti.com/lit/ug/swra124/swra124.pdf>)

## 7. 重新编译与上板准备

### 编译

以 Loryuwu 的 CC2510-ESL 源码作为起点。编译需要 GNU Make、支持 MCS-51 的 SDCC 和随 SDCC 提供的 `packihx`。`make` 从 C 源码生成 `firmware.hex`。WSL 可以执行默认构建目标，仓库的 `make clean` 使用 Windows CMD 语法。修改 `epd.h` 后用干净检出重新构建，因为 Makefile 的规则未跟踪头文件依赖。[SDCC 官网](https://sdcc.sourceforge.net/) · [固定版本 Makefile](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/Makefile)

已用 WSL Ubuntu 22.04 的临时 GNU Make 4.3 与 SDCC 4.0.0 试编提交 `fa01d703`，将 `EPD_SIZE` 改为 `213` 后可完整生成 HEX。校验通过，程序记录共 25,579 B、最后地址 `0x6446`，在 CC2510F32 的 32 KiB Flash 内。此次只验证构建链，板上启动和刷新状态待测。

### 接线与原厂固件备份

需要支持 CC2510 的 **TI CC Debugger** 或兼容编程器、五根信号线及稳定的约 3 V 目标板供电。TI 的 Windows 工具是第一代 **SmartRF Flash Programmer（8051）**。以下针号以 TI CC Debugger 目标连接器为准。适配板或第三方编程器应按自己的标识核对。[TI CC Debugger](https://www.ti.com/tool/CC-DEBUGGER) · [TI SmartRF Flash Programmer](https://www.ti.com/tool/FLASH-PROGRAMMER) · [TI 接线图，第 8–9 页](<https://www.ti.com/lit/ug/swru197h/swru197h.pdf#page=8>)

| CC Debugger 针号 | 信号 | 本机 |
| --- | --- | --- |
| 1 | GND | T1 |
| 2 | 目标电压检测 | T4 / VBAT+ |
| 3 | DC | T2 / `P2_2` |
| 4 | DD | T3 / `P2_1` |
| 7 | RESET_N | T5 |

原电池或独立电源供电时，第 9 脚的 3.3 V 输出留空。首次接通只识别芯片和尝试读取原厂程序。若可读取，用 `Read flash into hex-file` 导出两个独立文件，核对 CC2510F32 的 32 KiB 程序区和两次读出。芯片可被识别时仍可能开启调试锁。若原程序无法备份且需要保留原机，先保留这块板，拿备用板做首次烧录。外置 W25X10CL 属于独立存储，必要时另作备份。[TI 读出操作，第 7 页](<https://www.ti.com/lit/ug/swru069g/swru069g.pdf#page=7>) · [TI 调试锁说明，第 4–6 页](<https://www.ti.com/lit/ug/swra124/swra124.pdf#page=4>)

手头有经典 **ESP32 DevKit（ESP32-WROOM-32 系列）** 时，优先用 **ESP_CC_Flasher**。原项目已有 `esp32doit-devkit-v1` 构建目标，明确支持 CC2510。默认接线是 GPIO19 → T2 / DC、GPIO23 ↔ T3 / DD、GPIO33 → T5 / RESET、GND → T1。取下电池，用单路稳压 3.3 V 给 T4 供电，ESP32 与目标板共地。用户提供的参考照片是 Andrei 的 Arduino Pro Mini 加 USB 转串口方案。[ESP_CC_Flasher](https://github.com/atc1441/ESP_CC_Flasher) · [Andrei 的编程器照片](https://github.com/andrei-tatar/imagotag-hack/blob/dc0145f1e48d0131240a57750aaa8514d024423c/pictures/pic_isp.jpg)

ESP_CC_Flasher 页面上先点 **Detect CC**。确认识别且未锁时，再做 **Dump CC flash**。将大小填为 **32768**，读两次并分别保存，检查文件长度和 SHA-256 一致性。原网页预填 32767，少一个字节。本机的 ESP32-C3 接线和串口烧录结果见下文。[原网页操作和默认值](https://github.com/atc1441/ESP_CC_Flasher/blob/3c1f7ed9dc659b50d3a6b2e970bf88dce6e9b8c9/data/index.htm#L54-L70)

本机采用 ESP32-C3，USB 串口为 `台架串口`。GPIO4 → T2 / DC，GPIO5 ↔ T3 / DD，GPIO6 → T5 / RESET_N，GND → T1。ESP_CC_Flasher 的 C3 构建使用 PlatformIO Espressif32 6.9.0，应用分区起址为 `0x10000`。串口版接收 Intel HEX 或 BIN，写前比对镜像 SHA-256，确认目标 ID 后发送全片擦除命令。复位前释放 DC 和 DD，由 CC2510 驱动这两根复用线。[USB 串口工具](烧录工具/CC2510串口/cc2510_serial.py)

### 首个本机固件

1. 2026-11-22 已用 SDCC 4.0.0 编译白灯测试程序，经 C3 串口全片擦除并写入。本机原厂主 Flash 未备份，原工具在首读 `0xB6` 时中止备份，擦除前的实际锁状态无法再确认。白灯程序复位后，C3 采到 `P2_2` 先开升压，约 10–11 ms 后 `P2_1` 拉高，白灯控制脚高电平约 433–434 ms，随后两脚低电平约 541–542 ms，周期约 0.99 s。用户目视确认白灯正常闪烁。[白灯程序源码](firmware/white-blink/white_blink.c) · [两条控制支路实测点位](分析图/RFRTx023J_焊盘与排线追线.html#led)
2. 屏幕测试选择 `EPD_SIZE = 213`，即 104 × 212。上板前核对 `P0_0` 到屏电源开关、F15/F16 供电、BUSY 极性和原厂刷新时序。参考代码默认选 2.66 英寸，入口还打开了 RGB 测试和实验性局刷。首版屏幕程序只跑一次全刷，给 BUSY 等待设超时，并按已核实的时序关屏。两幅 1 bit 图像平面合计 5,512 B，超过片内 4 KiB SRAM，可以从程序存储器或逐行送出。[屏幕配置](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/src/display/epd.h#L25-L39) · [参考程序入口](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/src/main.c#L26-L60) · [龙亭旧款小尺寸 BWR 刷新流程](<https://docs.pervasivedisplays.com/knowledge/Archives/Hardware/Screens/small-epds/BWR-globalonly.html>)
3. GPIO 和刷屏验证后再逐项接入闪存、NFC 和无线功能。近型 GL140 的 RGB 控制与闪存 SPI 共享引脚，复用方式要结合本机实测。参考固件的 UART 也使用开屏时所需的 `P0_5`，同一时间只能为该脚选择一种功能。[参考板端口分配](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/README.md#pinout-del-cc2510)

### 复位后独立读回

复位重进调试的首读状态为 `0xB6`。新版串口烧录器按 CC2510 手册第 11.3 节发送调试 NOP 刷新状态，测得 `0xB2`，同时两条指令回显正确。独立读取白灯固件所得 32 KiB 与烧录镜像逐字节一致。此结果确认擦除后的调试口可正常读写。[CC2510 手册第 11.3 节](<https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=69>)

### RGB 渐变测试

RGB 固件使用软件 PWM，每约两秒过渡到另一种伪随机选取的目标色。白灯关闭，升压保持使能。RGB 和外置 Flash 片选沿用 GL140 的端口分配，具体颜色和本机 SPI 连线仍待核对。C3 串口完成空白检查、写入和 32 KiB 校验。再次复位后也独立读回 32 KiB 与 RGB 镜像逐字节匹配。C3 被动采样 2.8 秒，T2 保持高电平，T3 保持低电平。用户目视确认 RGB 渐变正常。[RGB 源码](firmware/rgb-drift/rgb_drift.c)

全刷命令已有具体差异可供比对。当前参考源码向 `0x11` 附带一个数据字节来触发全刷，龙亭旧款 BWR 的公开流程用无数据字节的 `0x12`。本机 E1 可用原机抓到的一次正常全刷或 E1 对应资料确认。[参考代码的全刷例程](https://github.com/Loryuwu/CC2510-ESL/blob/fa01d70304286a2a317884984ea82e46982c4255/src/display/epd.c#L111-L123) · [龙亭 COG 更新流程](<https://docs.pervasivedisplays.com/knowledge/Archives/Hardware/Screens/small-epds/BWR-globalonly.html>)

### nRF51822 单向无线闪灯实测

2026-11-22，经合宙 DAPLink 烧录 nRF51822，经 ESP32-C3 的 `台架串口` 烧录价签 CC2510。nRF51822 原先开启了整片读保护，原程序无法备份。经授权全片擦除后，`UICR.RBPCONF` 恢复为 `0xFFFFFFFF`。发射镜像的 452 B 及价签的 32 KiB 主 Flash 都通过了回读校验。测试中 N51822 由 DAPLink 的 3V3 供电。[Nordic nRF51 参考手册](<https://docs.nordicsemi.com/bundle/nRF51RM_v3.0/page/RM/nrf51/intro.html>) · [TI CC2510 数据手册](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>)

单向固件在 2440 MHz、250 kbps GFSK 下约每秒发一帧。帧包含 `D3 91` 同步字、`EPAP`、16 位小端包序号、`A7` 和单字节异或校验。价签验过帧后先使能升压，约 10 ms 后拉高白灯控制脚 100 ms。C3 被动采样看到发射时的 1,000 ms 间隔，SWD 暂停发射端的 2.8 s 窗口内两脚始终为低，恢复发射后再次采到 100 ms 脉冲。

### nRF51822 与价签双向 ACK 实测

双向固件沿用 2440 MHz、250 kbps GFSK 和原请求帧。价签验包后给发射端留约 4 ms 切换到接收，再发送 `D3 91`、`ACK!`、原序号、`5A` 和异或校验。价签随后触发白灯，C3 在 T3 采到 100 ms 高电平。nRF51822 在同一周期的前 60 ms 内检查回包，只有 ACK 帧类型、包序号和校验匹配时才触发板载红灯。[发射源码](firmware/rf-link-test/nrf51822/sender.c) · 发射 HEX · [接收源码](firmware/rf-link-test/cc2510/radio_rx.c) · 接收 HEX

2026-11-22 用合宙 DAPLink 写入并独立读回 nRF51822 的 812 B 镜像。价签仍运行原单向固件时，连续 5 次发包全部超时。用 ESP32-C3 写入新版价签固件并回读校验 32 KiB 后，三轮采样分别收到 7/10、9/11、27/30 个有效 ACK。30 包测试中有 3 次超时，其中 1 次读到未通过校验的回包候选。有效 ACK 的序号和载荷由 SWD 诊断区 `0x20000000` 读回校验，周期起点到有效 ACK 约 6.02 ms。SWD 读到 nRF51822 的红灯控制脚有约 140 ms 的低电平脉冲。

### 双向链路丢包排查

250 kbps 下每个字节占约 32 µs。在 26 MHz CC2510 上，按 SDCC 汇编和 TI 指令周期表估算，旧版 RX 取字节路径约 1.4 µs，TX 填字节路径约 4.2 µs。验包、记录和白灯控制均在收完一帧后进行，足够在下一次每秒一次的请求到来前结束。[TI SWRS055G，第 54 页指令周期表、第 185–188 页射频数据寄存器](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>)

| 实机对照 | 有效 ACK | 观测 |
| --- | ---: | --- |
| 2440 MHz，原逐字节发送 | 37/44 | 7 次超时中，5 次价签已有白灯脉冲，2 次未出现白灯。 |
| 2476 MHz，只换频率 | 22/44 | 多数超时未出现白灯。额外读出 `XDATA F080` 诊断时，价签已验过 103 个请求，接收错误计数为 0，ACK 发送错误计数为 5。 |
| 恢复 2440 MHz，DMA 与 1 次重试 | 60/62 | 57 次首发通过，3 次重试通过。价签诊断共计 109 个有效请求、109 次正常发出 ACK、0 次 ACK 发送错误。 |

现场扫到 2442 MHz 的 2.4 GHz Wi-Fi。切到 2476 MHz 后，首发成功率反而下降，空口丢包的具体干扰源仍待定位。最终固件使用 2440 MHz，价签 DMA 通道 0 按射频请求把 8 个 ACK 字节送入 `RFD`，将数字 DC 滤波开启时的接收中频改为 177.7 kHz。nRF51822 首发超时后在本周期约 200 ms 和 400 ms 各有一次重试机会。重试帧用 `A6` 标记，沿用原包序号。价签认出已经处理过的重试帧时只补发 ACK，避免同一请求闪两次白灯。被动采样已看到首次未收包时在重试后首次闪灯，以及首包已闪灯、重试获 ACK 时只闪一次两种情况。[TI CC2510，第 204 页接收中频示例](<https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=204>) · [TI DN107 固定长度 DMA 发包](<https://www.ti.com/lit/an/swra164a/swra164a.pdf#page=8>) · [nRF51822 源码](firmware/rf-link-test/nrf51822/sender.c) · [CC2510 源码](firmware/rf-link-test/cc2510/radio_rx.c)

恢复 ESP32-C3 的原烧录器应用后，两端保持新版运行。连续 63 个有效统计请求全部收到匹配 ACK，56 个首发通过，4 个第一次重试通过，3 个第二次重试通过。成功尝试的 ACK 用时为 6.009–6.015 ms，从该次触发发射起算。nRF51822 镜像 · CC2510 镜像

在用户所述约 10 cm 内的摆放条件下，nRF51822 仍由合宙 DAPLink 的 3V3 单路供电。启用 2.7 V 电源告警后观察 22 个请求，全部收到 ACK，告警计数为 0，序号连续，复位原因寄存器保持原值。23 个地址匹配回包的 RSSI 在 −54 至 −53 dBm。结束后恢复了原告警和射频快捷任务配置。该测量覆盖近距离回包强度和电源告警阈值，天线效率和更远距离的表现还需要单独测量。[Nordic nRF51 参考手册，电源告警和 RSSI](<https://docs.nordicsemi.com/bundle/nRF51RM_v3.0/page/RM/nrf51/intro.html>)

同一摆放下临时将 nRF51822 发射功率从 0 dBm 降到 −12 dBm，17 个请求全部收到 ACK，期间共发出 3 次重试。试验结束后恢复了 0 dBm。[Nordic nRF51 参考手册，TXPOWER](<https://docs.nordicsemi.com/bundle/nRF51RM_v3.0/page/RM/nrf51/intro.html>)

### 白灯负载与首发丢包对照

2026-11-22，保持接线、供电和用户所述不到 10 cm 的摆放。nRF51822 仍用 2440 MHz、0 dBm 和原来的固件。价签用同一个临时诊断固件交替开关白灯，依次测开、关、关、开。关灯模式同时关闭 `P2_2` 升压使能和 `P2_1` 白灯输出，C3 被动采样确认两脚为低。两种模式均保留 10 ms 和 100 ms 的等待。价签记录每次验过的包序号、首发或重试标记，以及本机 ACK 发送结果，再与 nRF51822 的序号和重试计数逐一对齐。每段第一条读数作为计数基准，只统计其后已完成的请求。

| 白灯和升压 | 可对齐首发 | 首发成功 | 价签未验到请求 | 价签本地 ACK 发送失败 | 价签发完 ACK，nRF 未验到 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 开，第 1 段 | 37 | 36 | 1 | 0 | 0 |
| 关，第 1 段 | 38 | 35 | 1 | 0 | 2 |
| 关，第 2 段 | 38 | 33 | 2 | 0 | 3 |
| 开，第 2 段 | 38 | 35 | 2 | 0 | 1 |
| 开，合计 | 75 | 71 | 3 | 0 | 1 |
| 关，合计 | 76 | 68 | 3 | 0 | 5 |

开灯组的请求方向首发失败序号为 `613、758、775`，回包方向为 `771`。关灯组的请求方向为 `647、694、711`，回包方向为 `643、660、690、707、724`。12 个首发失败里有 11 个由重试补回，关灯组 `647` 最终超时。

当前程序先发完 ACK，再启动升压和白灯。关闭白灯和升压后两类丢包仍出现，首发成功率也没有改善。这一轮数据不支持把白灯负载当作主要原因。端点记录可定位首发失败的方向，价签 VBAT 瞬态和具体射频干扰源仍未测定。

测试结束后已恢复并校验价签原测试固件和 C3 原烧录器应用。被动采样确认白灯控制脉冲约 100 ms，nRF51822 的有效 ACK 计数继续递增。

### ESP32-C3 Wi-Fi 开关与首发丢包对照

2026-11-22，保持原接线和摆放，nRF51822 与价签继续用 2440 MHz，价签白灯启用。用同一套逐包诊断固件按 C3 Wi-Fi 关、开、关测量。关闭时 C3 从重启直接进入 USB 串口模式，跳过 Wi-Fi 初始化，并在整个窗口内保持串口模式。开启时从串口确认 C3 已接入 Wi-Fi、拿到 IP 且网页已启动后才记录。连网窗口没有专门制造大流量。

| C3 Wi-Fi | 可对齐首发 | 首发成功 | 价签未验到请求 | 价签本地 ACK 发送失败 | 价签发完 ACK，nRF 未验到 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 关，第 1 段 | 42 | 40 | 2 | 0 | 0 |
| 开，连网对照 | 62 | 59 | 3 | 0 | 0 |
| 关，第 2 段 | 42 | 40 | 2 | 0 | 0 |
| 关，合计 | 84 | 80 | 4 | 0 | 0 |

关闭时首发失败率为 4.76%，连网时为 4.84%。7 次均为请求方向首发未验到，均在第一次重试补回。三段的失败序号分别为 `1146、1163`、`1193、1210、1227` 及 `1274、1291`。各段内相邻失败相隔 17 个包，按每秒一帧约为 17 秒。当前数据未显示 C3 自己的 Wi-Fi 在平常连网时明显增加丢包，17 秒间隔的来源待定位。

补充窗口继续关闭 C3 Wi-Fi，仅在 nRF51822 的序号 `1341` 和 `1394` 两个边界读 SWD 计数，中间断开调试会话。53 个请求中，51 个首发成功，2 个由重试补回。本地 ACK 发送失败和回包方向首发失败均为 0。价签日志中的请求首发缺口为 `1355、1372`，相隔 17 个包。该间隔可在无连续 SWD 轮询的窗口重现，先前序号的模 64 相位关系未能完整预测这次缺口。

试验结束后恢复并校验价签和 C3 原固件。复测有白灯脉冲及匹配 ACK，C3 停在纯串口运行模式，Wi-Fi 未启动。此状态不写入启动配置。

### 发包周期改为 1.1 秒的复测

2026-11-22，仅修改 nRF51822 的 `CYCLE_US` 为 `1100000`。ACK 窗口为 60 ms，重试仍在周期内约 200 ms、400 ms。保持原接线、摆放、2440 MHz 和价签开灯。C3 在准备阶段完成串口接管后才开始采样，整个采样窗口保持 USB 纯串口模式。[nRF51822 源码](firmware/rf-link-test/nrf51822/sender.c)

定时器比较寄存器实读为 `1100000`，连续请求时间差的主机测量中位数为 1100 ms。序号 `79–197` 共 119 个可逐包对齐的首发，115 个成功，4 个价签未验到有效请求，价签本地 ACK 发送失败 0 次，价签已发完 ACK 而 nRF 未验到也为 0 次。4 个失败均在第一次重试补回。

| 相邻请求首发失败序号 | 间隔包数 | 主机记录时间差 |
| --- | ---: | ---: |
| `80 → 111` | 31 | 34.096 s |
| `111 → 142` | 31 | 34.094 s |
| `142 → 173` | 31 | 34.098 s |

按 1.1 秒发包，每 17 包应间隔 18.7 秒。本轮实测间隔改为 31 包、约 34.1 秒，接近 17 秒的两倍。例如，如果有一个尚未实测的 102.4 ms 周期信号，按名义时钟计算，原来 17 秒与该周期整数倍相差 1.6 ms，这次 34.1 秒相差 0.8 ms。时间数据与按固定周期发包碰上某个重复窗口的情形相容，物理周期和干扰源仍待定位。

测试结束后恢复并校验价签原收发固件和 C3 原烧录器。C3 留在 USB 纯串口模式，nRF51822 留在新 1.1 秒版本。恢复后确认 ACK 计数继续增长，价签相邻白灯控制脉冲间隔为 1100 ms。

### 2402 MHz 换频与关闭桌下 AP 对照

2026-11-22，保持 1.1 秒发包、DMA ACK、重试时序、C3 关闭 Wi-Fi、摆放和接线。先将 nRF51822 `RADIO.FREQUENCY` 写为 `2`，价签 `FREQ2:FREQ1:FREQ0` 写为 `5C:62:76`，中心频率约 2402 MHz。桌下 2.4 GHz AP 在这一轮进行中由用户关闭，整轮跨越开关时点。[TI SWRA475A 图 7](<https://www.ti.com/lit/an/swra475a/swra475a.pdf>)

2402 MHz 窗口覆盖首发序号 `88–237`。150 个首发中 149 个通过，唯一的请求方向失败是 `177`，在第一次重试补回。价签本地 ACK 发送失败和回包方向失败均为 0。收到 AP 已关闭的消息时，主机读到最新已完成的序号为 `210`，后面的 `211–237` 共 27 个首发全部通过。整轮结果可用于评价 2402 MHz 的链路表现，不能直接当作统一 AP 状态下的频点对照。

用户关闭桌下 AP 后，再切回此前有规律漏包的 2440 MHz 测 150 个连续首发，范围为 `55–204`。连续发包间隔实测中位数为 1100 ms。139 个首发通过，6 个价签未验到请求，5 个价签发完 ACK 而 nRF 未验到回包，0 个价签本地 ACK 发送失败。11 个漏包均由重试补回，最终超时为 0。请求方向的 `75 → 106 → 137 → 168 → 199` 持续相隔 31 包，实测约 34.1 秒。回包方向也有 `114 → 145 → 176` 的同样间隔。关掉被测 AP 后该规律依然出现。现有对照支持将链路设在 2402 MHz，尚未通过空口捕获定位剩余周期性干扰的来源。

### 桌面路由器和苹果设备的补充对照

用户随后发现桌面近处还有一台 2.4 GHz 路由器。桌下 AP 关闭条件的首轮测试期间，这台桌面路由器的 2.4 GHz 仍开启。用户关闭 Mac 的 Wi-Fi 与蓝牙、关闭 iPhone，并关闭桌面路由器的 2.4 GHz Wi-Fi 服务后，用同一 2440 MHz、1.1 秒固件采集首发序号 `122–271`。150 个首发中 149 个通过，价签未验到的序号 `166` 在第一次重试补回。本地 ACK 发送失败、回包方向失败和最终超时均为 0，未看到连续间隔 31 包的失败。用户随后核实这一阶段桌面路由器的 2.4 GHz 射频仍开启，测试状态应记为 Wi-Fi 服务关闭而射频仍开。本阶段也一并改变了苹果设备状态。[Apple AirDrop 技术原厂说明](<https://support.apple.com/guide/security/airdrop-security-sec2261183f4/web>)

用户确认桌面路由器的 2.4 GHz 射频彻底关闭后，以同一 2440 MHz、1.1 秒、C3 纯串口条件从头采集首发序号 `77–226`。150 个首发全部成功，请求漏包、价签本地 ACK 发送失败、回包漏包、重试和最终超时均为 0。与仅关闭桌下 AP 的同频结果相比，规律性漏包在最新环境下未重现。苹果设备已在上一阶段一并关闭，两种环境的差异支持附近无线活动是重要因素，数据尚不能把先前的每一类漏包唯一归到指定设备或帧类型。

对照测试结束后，两端恢复 2402 MHz、1.1 秒的正式收发固件并通过回读校验。C3 恢复原烧录器应用，留在 USB 纯串口模式。复测 ACK 计数递增，白灯控制脉冲间隔为 1100 ms。

自定义 2.4 GHz 双向链路按最后一轮 150/150 首发结果验收通过，停止空口测试。近距离的宽带 Wi-Fi 突发可以覆盖窄带 GFSK 的同步字或有效载荷，固定周期会让相位重合反复发生。本次无空口抓包，Beacon 是与丢包节奏相符的推断。后续链路可优先选现场干扰较低的信道，继续使用 ACK、超时、重试与去重，并在重试间隔加入随机抖动。拥挤环境可再增加受双方同步控制的备用信道。[TI SWRA475A](<https://www.ti.com/lit/an/swra475a/swra475a.pdf>)

### E2213JS0E1 三色全刷实测

按 `EPD_SIZE = 213` 编译了 104 × 212 的一次性测试固件。第一阶段保持屏幕偏压升压关闭，检查 `P0_0` 低有效逻辑供电、`P2_0` 复位、`P1_3` BUSY，再发送 `00 0E` 软复位。第二阶段检查通过后才初始化并发送黑、红两平面，每平面 2,756 B。程序依次执行 `04` 开升压、`12` 刷新和 `02` 关升压，并关闭逻辑供电。这套命令取自原厂近型 C/J 流程。[小尺寸 BWR 原厂流程](<https://docs.pervasivedisplays.com/knowledge/Archives/Hardware/Screens/small-epds/BWR-globalonly.html>) · [原厂 PDLS 参考归档](<https://github.com/PervasiveDisplays/PDLS_EXT3_Basic_Global>) · [测试源码](firmware/epd-213/panel.c)

原装 E2213JS0E1 接回后，CC2510 镜像写入并回读校验通过。供电打开时硬件复位后 BUSY 由低变高，`00 0E` 后又出现一次低、高转换。在全刷中 `04`、`12`、`02` 均有 BUSY 响应，`12` 后 BUSY 持续低电平约 23.9 秒，回到高电平后正常关闭偏压和逻辑供电。由此确认本机屏供电控制低有效、BUSY 低有效、四线 SPI 和全刷流程可用。用户目视确认画面为白底、黑块和红块。F15/F16 的供电电压及各偏压节点尚未实测。[实机串口轨迹](firmware/epd-213/全刷实测.txt)

使用用户提供的透明底人物图生成了白底竖版 104 × 212 黑、白、红画面。黑、红两个 1-bit 平面各 2,756 B，存入 CC2510 程序 Flash，并通过 `0x10`、`0x13` 发送。固件回读校验通过，人物全刷时 BUSY 持续低电平约 23.9 秒，之后正常关屏。[公开构建使用的测试图](docs/assets/test-pattern.png) · [实机串口轨迹](firmware/epd-213/portrait/人物全刷实测.txt)

### E2213JS0E1 灰阶可行性

Dmitry Grinberg 在 Chroma29 的黑白红屏上重写驱动波形，分四阶段完成三色底图、两档灰、黑红修边和白色修边。其源码为该屏设置专用偏压和 LUT，并为每个阶段重发两幅像素映射。本机面板型号不同，已验证的是 PDI 小尺寸 BWR 的内置波形全刷。原厂公开档案未给 E2213JS0E1 的逐像素灰阶波形，其他面板的参数也未在这块屏上验证。[作者原文](<https://dmitry.gr/?r=05.Projects&proj=29.%20eInk%20Price%20Tags>) · [作者源码归档](<https://dmitry.gr/?r=05.Projects&proj=29.%20eInk%20Price%20Tags>) · [原厂小尺寸 BWR 刷新流程](<https://docs.pervasivedisplays.com/knowledge/Archives/Hardware/Screens/small-epds/BWR-globalonly.html>)

另做了三轮逻辑上电的只读探测。`P0.3` 释放后能收到屏驱动回传，三轮都为 `0x70=0x00`、`0x71=0x13`，更换 SDA 弱上拉与下拉仍得到相同数据。UltraChip 参考手册将 `0x70` 定义为 OTP 中的 LUT 修订码，它不足以唯一识别驱动型号或确定适合本屏的灰阶波形。探测期间保持面板偏压关闭。[原始记录](firmware/epd-213/CoG_只读探测.txt)

图片工具可先在 104 × 212 的画布上做灰度误差扩散。屏幕通过黑白点的比例表现中间亮度，红灰模式在红色区域保留真实的红色像素。双平面传输和已有的历史图片格式可以继续使用。[图片工具说明](firmware/image-update/README.md)

### 通过无线或 NFC 更新图片

已在 GU440 上烧录接收固件，并在 nRF51822 上烧录发送固件。Windows 上位机通过合宙 DAPLink 的 SWD 邮箱写入图像，nRF51822 经 2402 MHz 把 5,512 字节发送到价签。传输号 `47821` 实机收到刷新完成状态，价签 Flash 中新图像与上位机逐字节一致。

一加 Android App 实机通过 NTAG SRAM 透传写入并读回一张完整图像，用户确认屏幕刷新。退出图片 App 后普通触碰仍能从 NFC 进入原 B 站直播间。CC2510 双图像槽分别保留了 NFC 与后续无线写入的图像。该固件以台架开发为目标，持续接收射频。 [图片更新用法和验证结果](firmware/image-update/README.md) · [NXP AN11579](<https://www.nxp.com/docs/en/application-note/AN11579.pdf>)
