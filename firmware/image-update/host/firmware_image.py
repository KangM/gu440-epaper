"""Extract and authenticate the CC2510 application bank for firmware OTA."""

import struct


APP_START = 0x0800
APP_END = 0x6000
FW_BYTES = APP_END - APP_START
FW_KEY_BYTES = 16


def load_firmware(path):
    suffix = path.suffix.lower()
    if suffix == ".hex":
        from intelhex import IntelHex

        source = IntelHex(str(path))
        if not APP_START <= (source.maxaddr() or 0) < APP_END:
            raise ValueError("固件地址必须在 GU440 的应用分区内。")
        # Any low-address bootstrap records are excluded from every OTA payload.
        data = bytes(source.tobinarray(start=APP_START, end=APP_END - 1))
    elif suffix == ".bin":
        data = path.read_bytes()
    else:
        raise ValueError("请选择 Intel HEX 或仅包含应用分区的 BIN 文件。")
    validate_firmware(data)
    return data


def validate_firmware(data):
    if len(data) != FW_BYTES:
        raise ValueError(f"GU440 应用分区镜像应为 {FW_BYTES} B。")
    entry = int.from_bytes(data[1:3], "big")
    if data[0] != 0x02 or not APP_START <= entry < APP_END:
        raise ValueError("GU440 应用分区起始地址没有有效的启动跳转。")


def load_key(path):
    key = path.read_bytes()
    if len(key) != FW_KEY_BYTES:
        raise ValueError("固件更新密钥必须是 16 字节的原始二进制文件。")
    return key


def firmware_tags(key, transfer, crc, data):
    from cryptography.hazmat.primitives.ciphers import algorithms
    from cryptography.hazmat.primitives.cmac import CMAC

    cipher = algorithms.AES128(key)
    identity = struct.pack("<H2xI", transfer, crc)
    begin = CMAC(cipher)
    begin.update(b"G440BEG1" + identity)
    commit = CMAC(cipher)
    commit.update(b"G440IMG1" + identity)
    commit.update(data)
    return begin.finalize(), commit.finalize()
