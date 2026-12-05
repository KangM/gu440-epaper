# 价签 NFC 传图

直播间地址继续由 NTAG 的 NDEF EEPROM 提供。普通碰触用手机系统读取。传图 App 在前台主动读写 NFC-A，用 64 B SRAM 在手机与 CC2510 之间分块传输。整幅 104 × 212 图像是 5,512 B，持久图像由 CC2510 管理。

固件只写 NTAG 的 SRAM 和当前会话寄存器。读写口仍沿用已验证的 `P0_4` SDA、`P0_6` SCL、`P1_0` 供电控制以及 7 位 I²C 地址 `0x55`。握手轮询会话状态，尚未依赖本机未验证的 FD 引脚。

低功耗接收固件待机时释放 `P1_0` 的电源驱动及 SDA/SCL，手机射频场可以为标签的被动 NDEF 读取供电。CC2510 每次定时唤醒都为 I²C 侧重新供电，等待约 2 ms 后检查 `RF_FIELD_PRESENT`。检测到手机后，整次 SRAM 会话保持供电。标签贴在手机上时，首次 App 读写需要等到这次唤醒采样。

## 手机操作顺序

1. 在前台开启 Android Reader Mode，使用 `FLAG_READER_NFC_A | FLAG_READER_SKIP_NDEF_CHECK`，取得 `NfcA` 并连接。退出传图界面时关闭 Reader Mode，以恢复普通链接扫描。
2. 轮询 `3A EC ED`。返回应为 8 B，索引 0 是 `NC_REG`，索引 6 是 `NS_REG`。等到 `NC_REG & 0x41 == 0x41` 且 `NS_REG & 0x10 == 0`。
3. 发送 `A6 F0 FF` 加 64 B。前 32 B 是 `image_protocol.h` 中的请求帧，后 32 B 填零。Android `NfcA.transceive` 自动加射频 CRC。应用层 CRC16 仍须放进请求帧。
4. 轮询同一组会话寄存器，等到 `NC_REG & 0x41 == 0x40` 且 `NS_REG & 0x08 != 0`。用 `3A F0 FF` 读回 64 B 的回复，验证头 32 B 的 CRC、操作码、传输 ID 和偏移。
5. 读到 `FF` 后硬件将 SRAM 交回 CC2510。下一帧先重新确认步骤 2 的接收状态。失败的射频写可能已落到 SRAM，等当前帧回应或超时后再重试。

会话由价签轮询检测到 RF 场后开启，首次触碰需尽快发出命令。在 1.5 秒内没有有效请求或已消费的回复时，固件退出当前透传并等待移开手机。传图时保持手机贴近价签。首次上板应同时验证 App 中能双向收发，以及退出 App 后 Android、iPhone 仍可读原直播间。

## 双向 SRAM 回环检查

用 SDCC 执行 `make`，得到 `build/nfc-bench.hex`。它只运行 SRAM 回环，屏幕供电关闭，不接收无线图像。刷入前保留原 CC2510 镜像以便恢复。

发送下面的 32 B STATUS 请求，然后补 32 个零填满 SRAM。

```text
45 50 44 31 04 00 01 00 00 00 50 49 4e 47 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 b8 57
```

预期回复的前 32 B 如下，后 32 B 为零。

```text
41 43 4b 31 04 00 01 00 00 00 50 49 4e 47 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 2d 46
```

主控调试口可查看 `0xF100` 附近的诊断数据。签名为 `NFC1`，偏移 4 的值 1 表示已启动，`0xE0` 表示时钟失败。偏移 5 是已收到的有效帧数，偏移 6 是上一回复是否已入队。最近的请求和回复分别从偏移 `0x10`、`0x30` 开始。

这份独立回环固件已通过编译。后来的正式图片固件在同一块样机上验证了 NFC 双向传图、历史切换和普通触碰的共存。TagInfo 原厂签名校验未通过，芯片确切来源待核实。 [图片固件说明](../README.md)

[NXP NT3H2111/2211 数据手册](https://www.nxp.com/docs/en/data-sheet/NT3H2111_2211.pdf) · [NXP AN11579 双向通信指南](https://www.nxp.com/docs/en/application-note/AN11579.pdf) · [Android NfcA](https://developer.android.com/reference/android/nfc/tech/NfcA#transceive(byte%5B%5D)) · [Android Reader Mode](https://developer.android.com/reference/android/nfc/NfcAdapter#enableReaderMode(android.app.Activity,android.nfc.NfcAdapter.ReaderCallback,int,android.os.Bundle))
