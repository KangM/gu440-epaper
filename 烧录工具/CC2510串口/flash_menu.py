#!/usr/bin/env python3
"""CC2510 固件烧录菜单：列出可选固件，选一个烧进目标板。

用法：
    python flash_menu.py                # 交互式，菜单选择
    python flash_menu.py --list         # 只列清单，不烧
    python flash_menu.py 3              # 直接烧第 3 个
    python flash_menu.py --port COM5 3  # 指定串口
    python flash_menu.py --yes 3        # 跳过确认

烧录由同目录的 cc2510_serial.py 完成（ESP32-C3 桥 → CC2510 DD/DC）。
"""
import argparse
import subprocess
import sys
import time
import unicodedata
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
TOOL = HERE / "cc2510_serial.py"

APP_LIMIT = 0x5FF0
SEARCH = [
    REPO / "dist",
    Path(r"C:\Users\Chen\WorkBuddy\2026-12-06-01-25-49\gu440-ci\out\fw400"),
    REPO / "烧录工具" / "固件",
]

RULES = [
    ("minimal", "电流底噪探针，只启动时钟后睡 PM2"),
    ("noled", "低功耗 + NFC，无灯光驱动"),
    ("preoff", "低功耗 + NFC + 灯光，无自动关机"),
    ("lowpower-off10", "10 s 后自动关机，测关机脚用"),
    ("lowpower-ota", "低功耗 + OTA，ROM 顶格且无灯光"),
    ("lowpower-fd", "低功耗 + FD 唤醒"),
    ("lowpower-800", "低功耗，睡眠周期 0.8 s"),
    ("lowpower-1600", "低功耗，睡眠周期 1.6 s"),
    ("lowpower-5000", "灯光版 + 100 s 自动关机"),
    ("nfc-bench", "NFC 台架测试"),
    ("selftest", "自检固件"),
    ("capture", "抓包 / 诊断"),
    ("radio", "纯无线接收"),
    ("nfc", "NFC 常供电，不进睡眠"),
]


def width(text):
    return sum(2 if unicodedata.east_asian_width(c) in "WF" else 1 for c in text)


def pad(text, target):
    return text + " " * max(0, target - width(text))


def describe(name):
    lowered = name.lower()
    for key, label in RULES:
        if key in lowered:
            return label
    return "未知变体"


def rom_span(path):
    """返回 (代码结束地址, 空闲字节)；解析失败返回 (0, 0)。"""
    if path.suffix.lower() != ".hex":
        return 0, 0                  # 裸 .bin 没有地址信息，不算 ROM 余量
    end = 0
    try:
        text = path.read_text(encoding="ascii", errors="replace")
    except OSError:
        return 0, 0
    base = 0
    for line in text.splitlines():
        line = line.strip()
        if len(line) < 11 or not line.startswith(":"):
            continue
        try:
            kind = int(line[7:9], 16)
            count = int(line[1:3], 16)
            address = base + int(line[3:7], 16)
        except ValueError:
            continue                 # 畸形行不该让整个菜单崩掉
        if kind or not count or address >= APP_LIMIT:
            continue
        # 一条记录可能跨过 0x5FF0 边界，截到上限，免得算出负数余量。
        end = max(end, min(address + count, APP_LIMIT))
    return end, (APP_LIMIT - end if end else 0)


def collect():
    """扫描固件目录，按文件名去重，dist 优先。"""
    found, seen = [], set()
    for folder in SEARCH:
        if not folder.is_dir():
            continue
        for path in sorted(folder.iterdir()):
            if path.suffix.lower() not in (".hex", ".bin"):
                continue
            if "c3-bridge" in path.name.lower():
                continue             # ESP32-C3 桥接固件，不是 CC2510 镜像
            if path.name in seen:
                continue
            seen.add(path.name)
            found.append(path)
    return found


def size_text(path):
    return f"{path.stat().st_size / 1024:.0f} KB"


def free_text(path):
    end, free = rom_span(path)
    if not end:
        return "-"
    if free <= 0:
        return "已满"
    return f"剩 {free} B" if free >= 128 else f"{free} B 紧"


def listing(items):
    print()
    print("  " + pad("编号", 6) + pad("文件", 42) + pad("说明", 34) + pad("大小", 9) + "修改时间")
    print("  " + "-" * 6 + " " + "-" * 40 + " " + "-" * 32 + " " + "-" * 7 + " " + "-" * 16)
    for index, path in enumerate(items, 1):
        stamp = datetime.fromtimestamp(path.stat().st_mtime).strftime("%m-%d %H:%M")
        line = (
            "  " + pad(str(index), 6)
            + pad(path.name, 42)
            + pad(describe(path.name), 34)
            + pad(size_text(path), 9)
            + stamp
            + "   ROM " + free_text(path)
        )
        print(line.rstrip())
    print()


def find_port():
    try:
        from serial.tools import list_ports
    except ImportError:
        print("缺少 pyserial：pip install pyserial")
        return None
    ports = list(list_ports.comports())
    usb = [p for p in ports if "USB" in (p.hwid or "").upper()]
    spare = [
        p for p in ports
        if p not in usb
        and "BTHENUM" not in (p.hwid or "").upper()
        and "ACPI" not in (p.hwid or "").upper()
    ]
    pool = usb or spare
    if not pool:
        try:
            typed = input("没找到 USB 串口，手动输入（如 COM4，回车退出）: ").strip()
        except EOFError:
            return None
        return typed or None
    if len(pool) == 1:
        return pool[0].device
    print("检测到多个 USB 串口：")
    for index, port in enumerate(pool, 1):
        print(f"  {index}. {port.device}  {port.description}")
    try:
        choice = input("选择串口编号（回车用 " + pool[0].device + "）: ").strip()
    except EOFError:
        return pool[0].device
    if not choice:
        return pool[0].device
    if choice.isdigit() and 1 <= int(choice) <= len(pool):
        return pool[int(choice) - 1].device
    return choice


def main():
    parser = argparse.ArgumentParser(description="CC2510 固件烧录菜单")
    parser.add_argument("choice", nargs="?", help="固件编号或文件名片段")
    parser.add_argument("--port", help="串口，缺省自动检测")
    parser.add_argument("--list", action="store_true", help="只列清单")
    parser.add_argument("--yes", action="store_true", help="跳过确认")
    args = parser.parse_args()

    items = collect()
    if not items:
        print("没有找到固件。检查 dist/ 或 烧录工具/固件/ 目录。")
        return 1

    print()
    print("  CC2510 固件烧录   ·   工具链 SDCC 4.0.0 变体优先")
    for folder in SEARCH:
        if folder.is_dir():
            print("  固件目录：" + str(folder))
    listing(items)

    if args.list:
        return 0

    raw = args.choice
    if not raw:
        raw = input("选择固件编号（直接回车退出）: ").strip()
        if not raw:
            print("已取消。")
            return 0

    path = None
    if raw.isdigit():
        index = int(raw)
        if 1 <= index <= len(items):
            path = items[index - 1]
    else:
        matches = [p for p in items if raw.lower() in p.name.lower()]
        if len(matches) == 1:
            path = matches[0]
        elif len(matches) > 1:
            print("匹配到多个，请用编号：")
            listing(matches)
            return 1
    if path is None:
        print(f"无效选择：{raw}")
        return 1

    port = args.port or find_port()
    if not port:
        print("没有可用的串口。确认 ESP32-C3 烧录桥已插上、驱动正常，或用 --port 指定。")
        return 1

    print(f"  固件：{path}")
    print(f"  串口：{port}")
    print(f"  说明：{describe(path.name)}   ROM {free_text(path)}")
    print()
    print("  即将整片擦除目标板 Flash 并写入。")
    print("  烧录前请断开可调电源 / 台电，两边同时供电会互相顶。")
    if not args.yes:
        if input("  确认烧录？[y/N] ").strip().lower() not in ("y", "yes"):
            print("已取消。")
            return 0

    command = [sys.executable, str(TOOL), "--port", port, "write", str(path), "--erase-target"]
    started = time.monotonic()
    result = subprocess.run(command)
    elapsed = time.monotonic() - started
    if result.returncode == 0:
        print()
        print(f"  烧录完成，用时 {elapsed:.1f} s。板子已复位，正在运行新固件。")
    else:
        print()
        print(f"  烧录失败，退出码 {result.returncode}，用时 {elapsed:.1f} s。")
    return result.returncode


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\n已中断。")
        sys.exit(130)
