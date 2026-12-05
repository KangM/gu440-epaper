# GU440 电子价签复用

让退役的 **SES-imagotag VUSION 2.2 BWR GU440 R2.0** 用原装电路板和原装墨水屏显示自己的图片。本项目记录了 RFRTx023J 主板的追线、CC2510F32 固件开发和上板测试。屏幕为 **104 × 212**，支持黑、白、红三色。

![RFRTx023J 主板正面透光实拍](实拍图/透光正面无标签遮挡.jpg)

## 能做什么

- **电脑无线传图。** Windows 上位机完成裁切、预览和发送。USB DAPLink 把数据交给 nRF51822，后者经自定义 2.4 GHz 链路发送给价签。
- **手机贴近传图。** Android App 通过 NFC 透传写图、读回整图和切换历史图片。价签需要供电并运行兼容固件。电脑与手机共用最多三张旧图的历史列表。
- **无线更新价签程序。** 已在台架验证镜像认证、安装和启动失败自动回退。第一次安装引导器用有线烧录。OTA 使用单独配置的设备专用密钥。
- **定时监听省电。** 5 秒监听版在约 3.03 V 下，单台样机的 160 秒待机段平均约 **84 µA**。该实测用于比较固件工况，电池续航还没有做长期验证。

[![价签待机与定时监听电流波形](firmware/image-update/功耗实测/2026-11-23/待机-原始波形.png)](firmware/image-update/功耗实测/2026-11-23/无线推图与NFC功耗.md)

## 从这里开始

| 想看什么 | 文档 |
| --- | --- |
| 接线、芯片和屏幕 | [本机硬件分析](VUSION_22_GU440_硬件分析.md) · [交互追线图](分析图/RFRTx023J_焊盘与排线追线.html) |
| 编译、烧录、传图和 OTA | [固件与工具使用指南](firmware/image-update/README.md) |
| 待机、两种传图方式和刷屏能耗 | [功耗实测及波形](firmware/image-update/功耗实测/2026-11-23/无线推图与NFC功耗.md) · [原始采样与统计口径](docs/measurement-data.md) |
| NFC 读写正常，但屏幕不刷新 | [故障记录与排查](docs/troubleshooting.md#nfc-读写正常屏幕不刷新) |
| 从点灯到无线升级的研究过程 | [研究时间线](docs/research-timeline.md) · [中文视频脚本](docs/video-script.zh-CN.md) |
| 器件手册和公开参考 | [参考资料](docs/reference-sources.md) |

以上功能在本仓库记录的一块 GU440 R2.0 样机上验证。开始改装前先对照背壳型号、PCB 丝印和屏背标记。整片擦除会清除片内程序与数据。

## 许可

主项目原创代码采用 [MIT](LICENSE)，[ESP32-C3 调试桥](tools/esp32-c3-bridge/README.md)沿用上游 GPL-3.0。原创文档、照片和实测资料采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.zh-hans)。[参考资料与许可](docs/reference-sources.md)
