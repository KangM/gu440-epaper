"""Check the app stays clear of the boot area and active image."""
import argparse
from pathlib import Path


def read_hex(path):
    image = {}
    eof = False
    for line in path.read_text(encoding="ascii").splitlines():
        if eof or not line.startswith(":"):
            raise ValueError("Unexpected HEX record")
        record = bytes.fromhex(line[1:])
        count = record[0]
        address = int.from_bytes(record[1:3], "big")
        kind = record[3]
        if len(record) != count + 5 or sum(record) & 0xFF:
            raise ValueError("Bad HEX record")
        if kind == 0:
            if address + count > 0x6000:
                raise ValueError("Firmware overlaps the active image bank")
            for position, value in enumerate(record[4:-1], start=address):
                if position in image:
                    raise ValueError("Overlapping HEX records")
                image[position] = value
        elif kind == 1 and count == 0 and address == 0:
            eof = True
        else:
            raise ValueError("Unexpected address record")
    if not eof:
        raise ValueError("Missing HEX end record")
    return image


def check_application(image):
    if (image.get(0x0800), image.get(0x0801)) != (0x02, 0x08):
        raise ValueError("Incomplete application")
    vectors = [0, *range(3, 0x8C, 8)]
    boot = {offset + i: byte for offset in vectors
            for i, byte in enumerate((2, (0x0800 + offset) >> 8, offset))}
    if {address: byte for address, byte in image.items() if address < 0x0800} != boot:
        raise ValueError("Unexpected bytes in the reserved boot pages")
    if bytes(image.get(address, 0) for address in range(0x5FF0, 0x5FF4)) != bytes.fromhex("43 AE 02 22"):
        raise ValueError("Missing aligned ORL FCTL,#2 / RET flash DMA trigger")
    if bytes(image.get(address, 0) for address in range(0x5FF4, 0x5FF9)) != bytes.fromhex("75 AE 01 00 22"):
        raise ValueError("Missing aligned MOV FCTL,#1 / NOP / RET flash erase trigger")


def merge_boot(image, boot):
    if any(address not in range(3) and not 0x0090 <= address < 0x07F0 for address in boot):
        raise ValueError("OTA boot code overlaps a forwarded vector, device key or application")
    def program(start, size):
        return bytes(boot[address] for address in range(start, start + size))
    if program(0, 3) != b"\x02\x00\x90":
        raise ValueError("OTA reset vector points outside the boot entry")
    entry = program(0x0090, 9)
    if (entry[:4] != b"\x75\x81\x6f\x12" or entry[6:] != b"\x02\x08\x00" or
            not 0x00A4 <= int.from_bytes(entry[4:6], "big") < 0x07F0):
        raise ValueError("Unexpected OTA entry or installer address")
    if program(0x009A, 9) != bytes.fromhex("75 AE 02 22 75 AE 01 00 22"):
        raise ValueError("Missing boot-resident aligned flash triggers")
    image.update(boot)


def write_hex(path, image):
    addresses = sorted(image)
    records = []
    index = 0
    while index < len(addresses):
        start = addresses[index]
        data = bytearray()
        while index < len(addresses) and addresses[index] == start + len(data) and len(data) < 16:
            data.append(image[addresses[index]])
            index += 1
        record = bytes([len(data)]) + start.to_bytes(2, "big") + b"\x00" + data
        records.append(":" + (record + bytes([-sum(record) & 0xff])).hex().upper())
    records.append(":00000001FF")
    path.write_text("\n".join(records) + "\n", encoding="ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--boot", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if (args.boot is None) != (args.output is None):
        parser.error("--boot and --output are required together")
    image = read_hex(args.input)
    check_application(image)
    if args.boot:
        boot = read_hex(args.boot)
        merge_boot(image, boot)
        write_hex(args.output, image)
    print(f"Verified {len(image)} programmed bytes, boot vectors, image boundary and flash triggers")
