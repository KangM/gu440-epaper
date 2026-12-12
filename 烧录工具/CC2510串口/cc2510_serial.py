"""USB CDC tool for the ESP32-C3 programmer and CC2510F32."""
import argparse
import hashlib
from pathlib import Path
import re
import sys
import time

import serial


FLASH_SIZE = 32 * 1024
BLOCK_SIZE = 256


def load_hex(path, image):
    base, ended = 0, False
    written = bytearray(FLASH_SIZE)
    low, high = FLASH_SIZE, 0
    for number, text in enumerate(path.read_text(encoding="ascii").splitlines(), 1):
        text = text.strip()
        if not text:
            continue
        if ended or not re.fullmatch(r":[0-9a-fA-F]{10,520}", text):
            raise ValueError(f"Invalid Intel HEX record at line {number}.")
        record = bytes.fromhex(text[1:])
        count, address, kind = record[0], int.from_bytes(record[1:3], "big"), record[3]
        data = record[4:-1]
        if len(data) != count or sum(record) & 255:
            raise ValueError(f"Bad length or checksum at Intel HEX line {number}.")
        if kind == 0:
            start, end = base + address, base + address + count
            if end > FLASH_SIZE:
                raise ValueError(f"Record at line {number} exceeds the CC2510F32 Flash.")
            if any(written[i] and image[i] != value for i, value in enumerate(data, start)):
                raise ValueError(f"Conflicting bytes at Intel HEX line {number}.")
            image[start:end] = data
            written[start:end] = b"\x01" * count
            low, high = min(low, start), max(high, end)
        elif kind == 1 and address == 0 and count == 0:
            ended = True
        elif kind in (2, 4) and address == 0 and count == 2:
            base = int.from_bytes(data, "big") << (4 if kind == 2 else 16)
        elif kind not in (3, 5) or address != 0 or count != 4:
            raise ValueError(f"Unexpected Intel HEX record at line {number}.")
    if not ended:
        raise ValueError("Intel HEX end-of-file record is missing.")
    return low, high


def load_image(path):
    """Returns (image, start, length): only the programmed window is sent, so a
    24 KiB image does not pay for the blank 8 KiB tail of the 32 KiB Flash."""
    image = bytearray(b"\xff" * FLASH_SIZE)
    if path.suffix.lower() == ".hex":
        low, high = load_hex(path, image)
    elif path.suffix.lower() == ".bin":
        raw = path.read_bytes()
        if len(raw) > FLASH_SIZE:
            raise ValueError("The binary exceeds 32 KiB.")
        image[:len(raw)] = raw
        low, high = 0, len(raw)
    else:
        raise ValueError("Choose a raw .bin or Intel HEX .hex image.")
    if all(value == 0xff for value in image):
        raise ValueError("The Flash image contains no program bytes.")
    start = low & ~0xFF
    end = min((high + 0xFF) & ~0xFF, FLASH_SIZE)
    return bytes(image), start, end - start


class Programmer:
    def __init__(self, port):
        self.port = port
        self.pending = bytearray()

    def line(self, timeout=8):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            newline = self.pending.find(b"\n")
            if newline >= 0:
                result = bytes(self.pending[:newline]).strip()
                del self.pending[:newline + 1]
                return result
            self.pending.extend(self.port.read(self.port.in_waiting or 1))
        raise TimeoutError("No complete response from C3.")

    def expect(self, expected):
        while True:
            line = self.line()
            if line == expected:
                return
            if line != b"USB CC2510 READY":
                raise RuntimeError(line.decode("ascii", "replace"))

    def enter(self):
        deadline = time.monotonic() + 18
        while time.monotonic() < deadline:
            try:
                if not self.port.is_open:
                    self.pending.clear()
                    self.port.open()
                self.port.write(b"U")
                if self.line(0.5) == b"USB CC2510 READY":
                    return
            except TimeoutError:
                pass
            except serial.SerialException:
                self.port.close()
                time.sleep(0.25)
        raise TimeoutError("C3 did not enter USB programmer mode.")

    def detect(self, command=b"I"):
        self.port.write(command)
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            line = self.line(1)
            match = re.fullmatch(rb"ID ([0-9a-f]{4}) STATUS ([0-9a-f]{2})", line)
            if match:
                device, status = int(match[1], 16), int(match[2], 16)
                if device >> 8 != 0x81 or status == 0xff:
                    raise RuntimeError(f"No valid CC2510: ID=0x{device:04x} status=0x{status:02x}.")
                return device, status
        raise TimeoutError("No CC2510 identification response.")

    def read(self):
        _, status = self.detect(b"R")
        if status & 4:
            raise RuntimeError("CC2510 debug is locked. Flash read was skipped.")
        contents = bytearray()
        for offset in range(0, FLASH_SIZE, BLOCK_SIZE):
            prefix = f"DATA {offset:04x} ".encode()
            line = self.line()
            if not line.startswith(prefix):
                raise RuntimeError(f"Missing Flash block 0x{offset:04x}.")
            block = bytes.fromhex(line[len(prefix):].decode("ascii"))
            if len(block) != BLOCK_SIZE:
                raise RuntimeError(f"Invalid length for block 0x{offset:04x}.")
            contents.extend(block)
        self.expect(b"DONE 32768")
        return bytes(contents)

    def image_window(self, start, length):
        """Ask the bridge to take only [start, start+length). A bridge that still
        runs the old whole-chip protocol answers "IMAGE 32768"; fall back to that
        instead of failing halfway with a mismatched hash."""
        self.port.write(f"P {start:04x} {length:04x}\n".encode())
        while True:
            line = self.line()
            if line == f"IMAGE {start:04x} {length:04x}".encode():
                return start, length
            if line == b"IMAGE 32768":
                return 0, FLASH_SIZE
            if line != b"USB CC2510 READY":
                raise RuntimeError(line.decode("ascii", "replace"))

    def stage(self, image, start, length):
        start, length = self.image_window(start, length)
        self.port.write(hashlib.sha256(image[start:start + length]).digest())
        for offset in range(0, length, BLOCK_SIZE):
            self.port.write(image[start + offset:start + offset + BLOCK_SIZE])
            self.expect(f"STAGED {offset:04x}".encode())
        self.expect(b"IMAGE VERIFIED")
        return length

    def write(self, image, start, length):
        length = self.stage(image, start, length)
        self.port.write(b"C")
        expected = f"DONE VERIFIED {length}"
        deadline = time.monotonic() + 180
        while time.monotonic() < deadline:
            line = self.line(75).decode("ascii", "replace")
            print(line, flush=True)
            if line == expected:
                return
            if line.startswith("ERROR "):
                raise RuntimeError("Programming stopped before successful verification.")
        raise TimeoutError("Target programming timed out.")

    def leave(self):
        if self.port.is_open:
            self.port.write(b"W")
            self.expect(b"STARTING WEB")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM4", help="C3 serial port (default: COM4)")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("detect", help="read the chip ID and lock bit")
    read = commands.add_parser("read", help="read the 32 KiB main Flash")
    read.add_argument("output", type=Path)
    write = commands.add_parser("write", help="erase, program, and verify the 32 KiB main Flash")
    write.add_argument("image", type=Path)
    write.add_argument("--erase-target", action="store_true", help="confirm loss of original target Flash")
    args = parser.parse_args()

    if args.command == "write" and not args.erase_target:
        parser.error("write requires --erase-target")
    image, start, length = load_image(args.image) if args.command == "write" else (None, 0, 0)
    if args.command == "read" and args.output.exists():
        raise FileExistsError(f"Output already exists: {args.output}")

    port = serial.Serial(port=None, baudrate=115200, timeout=0.15, write_timeout=3)
    port.port, port.dtr, port.rts = args.port, False, False
    programmer = Programmer(port)
    try:
        programmer.enter()
        device, status = programmer.detect()
        state = "locked" if status & 4 else "unlocked"
        print(f"CC2510 ID=0x{device:04x} status=0x{status:02x} ({state})", flush=True)
        if args.command == "read":
            contents = programmer.read()
            with args.output.open("xb") as output:
                output.write(contents)
            print(f"{len(contents)} bytes, SHA-256 {hashlib.sha256(contents).hexdigest()}")
        elif args.command == "write":
            print(f"Staging {length} B @ {start:04x}, "
                  f"SHA-256 {hashlib.sha256(image[start:start + length]).hexdigest()}", flush=True)
            programmer.write(image, start, length)
    finally:
        try:
            programmer.leave()
        except (TimeoutError, RuntimeError, serial.SerialException):
            pass
        port.close()


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, serial.SerialException) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
