// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// 接线：GND→T1，GPIO3→T2(DC)，GPIO10→T3(DD)，GPIO6→T5(RESET_N)，3V3→T4。
//
// 没有用 GPIO2：它是 ESP32-C3 的 strapping 脚，上电时必须为高才能进入
// SPI Boot；而 T2(DC) 对地只有 3.2 kΩ，用 GPIO2 会在启动瞬间被拉低，
// 大概率直接掉进 joint download boot，表现为固件"不跑"。
// GPIO9 同理（下载模式），也不要占用。
constexpr uint8_t CCDEBUG_CLK = 3;
constexpr uint8_t CCDEBUG_DATA = 10;
constexpr uint8_t CCDEBUG_RESET = 6;
