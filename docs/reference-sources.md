# 资料与许可

## 板卡和屏幕

- SES-imagotag 的 R22S01 单型号规格列出 2 × CR2450、212 × 104、黑白红。系列手册的彩色 VUSION 2.2 条目给出 3 V、1100 mAh。FCC 送测照片是近型样机。[R22S01 原厂规格存档](https://web.archive.org/web/20241204143353id_/https://www.ses-imagotag.com.cn/wp-content/uploads/2018/12/datasheet_ESL_VUSION_2.2_BWR_2.4GHz.pdf) · [厂商系列手册 FCC 存档](https://fccid.io/2ACQM-EDG3-0220-B/User-Manual/User-Manual-5047301) · [认证变更备案](https://fccid.io/2ACQM-EDG2-0220-A)
- CC2510 的调试线、DMA、定时器和低功耗行为以 TI 文档为准。[CC2510 数据手册](https://www.ti.com/lit/ds/symlink/cc2510.pdf) · [调试接口](https://www.ti.com/lit/ug/swra124/swra124.pdf) · [射频 DMA](https://www.ti.com/lit/an/swra164a/swra164a.pdf) · [硅勘误](https://www.ti.com/lit/pdf/SWRZ014)
- E2213JS0E1 的全刷顺序以本机 BUSY 实测验证。PDI 近型 C/J 的时序资料用来对照。其他黑白红屏上的灰阶实验说明了如何用专用波形控制颜料移动。[PDI 型号命名](https://www.pervasivedisplays.com/product/model-name-explanation/) · [PDI 小屏全刷](https://docs.pervasivedisplays.com/knowledge/Archives/Hardware/Screens/small-epds/BWR-globalonly.html) · [Dmitry Grinberg 的价签与灰阶研究](https://dmitry.gr/?r=05.Projects&proj=29.%20eInk%20Price%20Tags)
- 板上小器件与近型板引脚按器件手册和导通实测核对。[GU440 追线](../分析图/RFRTx023J_焊盘与排线追线.html) · [GL120 项目](https://github.com/andrei-tatar/imagotag-hack) · [GL140 项目](https://github.com/Loryuwu/CC2510-ESL)

## 通信与测试

- NTAG 的 SRAM 窗口、握手和寄存器用 NXP资料核对。[NT3H2111/2211](https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf) · [AN11579](https://www.nxp.com/docs/en/application-note/AN11579.pdf)
- 手机的通用标签分发和 App 前台读卡由系统提供。[Android NFC](https://developer.android.com/develop/connectivity/nfc/nfc) · [Android Reader Mode](https://developer.android.com/reference/android/nfc/NfcAdapter) · [Apple 后台读标签](https://developer.apple.com/documentation/corenfc/adding-support-for-background-tag-reading)
- nRF51822 按 Nordic nRF51 射频寄存器手册配置。功耗数据由 IoT Power CC 在价签电源回路采集。[nRF51 Reference Manual](https://docs.nordicsemi.com/bundle/nRF51RM_v3.0/page/RM/nrf51/intro.html) · [IoT Power CC](https://wiki-zh.luatos.org/iotpower/cc/index.html)

## 授权

- 本项目原创程序适用 [MIT](../LICENSE)。Python、Android、SDCC、ARM 工具链和其他依赖各自沿用其上游许可。[SDCC 库的许可证](https://sourceforge.net/p/sdcc/wiki/SDCC%20Library%20Licenses/)
- 原创文档、口播稿、图和测量数据适用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)，署名可用 `GU440 电子纸价签研究 / zerobeyondlogic`。
- ESP32-C3 调试桥基于 [ESP_CC_Flasher GPL-3.0 版本](https://github.com/atc1441/ESP_CC_Flasher/tree/3c1f7ed9dc659b50d3a6b2e970bf88dce6e9b8c9)，相关补丁按上游 GPL-3.0 单独标明。
- 厂商手册、认证照片及其他项目的素材通过原出处链接引用。商标和第三方材料由各自权利人管理。
