"""Create the secret and wired image for one unprovisioned GU440 OTA build."""

import argparse
import secrets
from pathlib import Path

from intelhex import IntelHex


KEY_ADDRESS = 0x07F0
KEY_BYTES = 16
APP_START = 0x0800
APP_END = 0x6000


def provision(source: Path, key_path: Path, image_path: Path) -> None:
    if len({source.resolve(), key_path.resolve(), image_path.resolve()}) != 3:
        raise ValueError("Input, key output and wired image must be different files.")
    if key_path.exists() or image_path.exists():
        raise FileExistsError("Use new output paths to preserve any existing key or image.")
    image = IntelHex(str(source))
    addresses = set(image.addresses())
    if not {0, APP_START} <= addresses or image.maxaddr() >= APP_END:
        raise ValueError("Expected a combined GU440 bootloader and application HEX below 0x6000.")
    if addresses.intersection(range(KEY_ADDRESS, KEY_ADDRESS + KEY_BYTES)):
        raise ValueError("The input must leave the key block at 0x07F0 blank.")

    key = secrets.token_bytes(KEY_BYTES)
    while key == b"\xff" * KEY_BYTES:
        key = secrets.token_bytes(KEY_BYTES)
    image.puts(KEY_ADDRESS, key)

    # Always save the key before emitting an image that makes use of it.
    with key_path.open("xb") as output:
        output.write(key)
    with image_path.open("x", encoding="ascii") as output:
        image.write_hex_file(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--key-out", type=Path, required=True)
    parser.add_argument("--wired-hex", type=Path, required=True)
    arguments = parser.parse_args()
    provision(arguments.source, arguments.key_out, arguments.wired_hex)


if __name__ == "__main__":
    main()
