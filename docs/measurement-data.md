# 功耗采样与统计

原始电流、电压采样随 [v0.1.0 研究资料](https://github.com/zerobeyondlogic/gu440-epaper/releases/tag/v0.1.0) 发布。压缩包按日期分组。仓库同时保留 [第一轮报告](../firmware/image-update/功耗实测/2026-11-22/实测报告.md) 的 10 ms 波形和 [5 秒版本报告](../firmware/image-update/功耗实测/2026-11-23/无线推图与NFC功耗.md) 的完整插图。

- `native-*.csv` 由 IoT Power CC 采样导出。列名 `current_A` 是采集脚本的历史命名，**数值单位为 mA**。`host_unix_end` 是采集主机收到整批样本时的时间。按帧序号和帧内样本序号在 10 kS/s 下构造采样轴。
- `测试数据.iotpl` 是 PowerAnalyzer 保存的电压和电流波形，通过 PowerAnalyzer 可重开。空闲和 NFC 刻度以该记录开头为零点。选区统计按每个 8 ms 块的平均电压乘平均电流，再按时间积分。
- 无线试验阶段用 5 秒版报告标出的时间范围和同期主机事件核对。电压乘电流得到 mW，累计 mW·s 除以 3.6 得到 µWh。
- 电源约 3.03 V，采样覆盖价签单独供电回路。图上刷屏和提交的分界来自电流拐点，物理事件与主机确认的时刻可能有小幅偏差。
