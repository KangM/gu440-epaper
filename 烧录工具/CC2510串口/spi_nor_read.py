"""Read the W25X10CL behind the CC2510 using the C3's fixed SPI probe."""

import argparse
import hashlib
from pathlib import Path
import re
import sys

from cc2510_serial import Programmer, serial


SIZE = 128 * 1024
BLOCK = 512
W25X10CL = b"ef3011"


def identity(bridge):
    line = bridge.line(timeout=8)
    match = re.fullmatch(rb"SPI JEDEC ([0-9a-f]{6})", line)
    if not match:
        raise RuntimeError(line.decode("ascii", "replace"))
    return match[1]


def dump(bridge, operation):
    bridge.port.write(b"D")
    if identity(bridge) != W25X10CL:
        raise RuntimeError("JEDEC ID does not match the 128 KiB W25X10CL.")
    contents = bytearray()
    for address in range(0, SIZE, BLOCK):
        line = bridge.line()
        prefix = f"SPI DATA {address:06x} ".encode()
        if not line.startswith(prefix) or len(line) != len(prefix) + BLOCK * 2:
            raise RuntimeError(f"Invalid SPI block at 0x{address:06x}: {line[:80]!r}")
        contents.extend(bytes.fromhex(line[len(prefix):].decode("ascii")))
        if len(contents) % (16 * 1024) == 0:
            print(f"{operation} {len(contents)}/{SIZE}", file=sys.stderr, flush=True)
    bridge.expect(f"SPI DONE {SIZE}".encode())
    return contents


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM4", help="C3 serial port (default: COM4)")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("jedec", help="read the external NOR manufacturer and device ID")
    backup = commands.add_parser("read", help="read the whole NOR twice and verify the backup")
    backup.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.command == "read" and args.output.exists():
        raise FileExistsError(f"Output already exists: {args.output}")

    port = serial.Serial(port=None, baudrate=115200, timeout=0.15, write_timeout=3)
    port.port, port.dtr, port.rts = args.port, False, False
    try:
        bridge = Programmer(port)
        bridge.enter()
        if args.command == "jedec":
            port.write(b"J")
            print(f"JEDEC {identity(bridge).decode().upper()}")
        else:
            original = dump(bridge, "READ")
            if original != dump(bridge, "VERIFY"):
                raise RuntimeError("Independent reads differ. No backup was saved.")
            with args.output.open("xb") as output:
                output.write(original)
            print(f"Verified {len(original)} bytes, SHA-256 {hashlib.sha256(original).hexdigest()}")
    finally:
        port.close()


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
