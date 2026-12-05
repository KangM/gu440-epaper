"""Host side of the nRF51822 image uploader's SWD mailbox."""

from contextlib import contextmanager
from dataclasses import dataclass
from secrets import randbelow
import struct
import time
import zlib

from image_codec import IMAGE_BYTES, validate
from firmware_image import FW_BYTES, firmware_tags, validate_firmware


CONTROL = 0x20000000
IMAGE = 0x20000100
MAGIC = 0x31445045
VERSION = 1
PUSH = 1
QUERY = 2
HISTORY = 3
RESTORE = 4
FW_BEGIN, FW_DATA, FW_COMMIT, FW_STATUS = 5, 6, 7, 8
FEATURE_OTA = 1
FW_CHUNK_BYTES = 5120
FW_RECEIVING, FW_PENDING, FW_INSTALLED, FW_ROLLED_BACK, FW_FAILED = 1, 2, 3, 4, 5
IDLE, BUSY, SUCCESS, FAILURE = 1, 2, 3, 4
REFRESHED, REFRESH_FAILED = 3, 4
ACK_TIMEOUT = 3
ERRORS = {
    1: "传输参数无效",
    2: "nRF51822 图像 CRC 不匹配",
    3: "价签 ACK 超时",
    4: "价签拒绝请求",
    5: "nRF51822 射频错误",
    6: "nRF51822 晶振未就绪",
    7: "固件不认识该指令",
}
REMOTE_ERRORS = {
    1: "请求参数错误",
    2: "未找到此传输",
    3: "数据偏移不匹配",
    4: "价签 Flash 访问失败",
    5: "价签读回 CRC 不匹配",
    6: "价签正忙",
    7: "固件认证失败",
}


class TransferError(RuntimeError):
    pass


@dataclass(frozen=True)
class Mailbox:
    magic: int
    command: int
    state: int
    transfer_id: int
    size: int
    crc: int
    progress: int
    attempts: int
    last_op: int
    ack: int
    error: int
    phase: int
    finished_id: int
    version: int
    reserved0: int
    reserved1: int


@dataclass(frozen=True)
class HistoryEntry:
    image_id: int
    crc: int


@dataclass(frozen=True)
class FirmwareStatus:
    state: int
    transfer_id: int
    crc: int
    received: int


class Link:
    def __init__(self, target):
        self.target = target

    def sample(self):
        raw = self.target.read_memory_block8(CONTROL, 64)
        result = Mailbox(*struct.unpack("<16I", bytes(raw)))
        if result.magic != MAGIC or result.version != VERSION:
            raise TransferError("nRF51822 尚未运行图片推送固件，或需要重新上电。")
        return result

    def _ready(self):
        latest = self.sample()
        if latest.command or latest.state not in (IDLE, SUCCESS, FAILURE):
            raise TransferError(f"nRF51822 目前不能接收指令，状态 {latest.state}。")
        return latest

    def _run(self, command, transfer, timeout, progress=None):
        self.target.write32(CONTROL + 4, command)
        deadline = time.monotonic() + timeout
        previous = None
        while time.monotonic() < deadline:
            latest = self.sample()
            snapshot = (latest.progress, latest.attempts)
            if progress is not None and snapshot != previous:
                progress(*snapshot)
                previous = snapshot
            if (latest.command == 0 and latest.finished_id == transfer and
                    latest.state in (SUCCESS, FAILURE)):
                return latest
            time.sleep(0.12)
        raise TransferError("等待 nRF51822 执行完成超时。可查询状态后再重试。")

    @staticmethod
    def _new_transfer(latest, excluded_id=0):
        transfer = randbelow(65535) + 1
        while transfer in (latest.finished_id, excluded_id):
            transfer = transfer % 65535 + 1
        return transfer

    def _wait_refresh(self, transfer):
        deadline = time.monotonic() + 75
        time.sleep(1.5)
        while time.monotonic() < deadline:
            phase = self.query(transfer, allow_no_ack=True)
            if phase == REFRESHED:
                return
            if phase == REFRESH_FAILED:
                raise TransferError(f"图片已写入价签，屏幕刷新失败（传输号 {transfer}）。")
            time.sleep(1.0)
        raise TransferError(f"图片已写入价签，未收到屏幕刷新结果（传输号 {transfer}）。")

    def push(self, data, progress=None, confirm_refresh=True):
        validate(data)
        ready = self._ready()
        if ready.error == 6:
            raise TransferError(ERRORS[6])
        transfer = self._new_transfer(ready)
        for start in range(0, len(data), 512):
            self.target.write_memory_block8(IMAGE + start, list(data[start:start + 512]))
        self.target.write_memory_block32(CONTROL + 12, [transfer, IMAGE_BYTES, zlib.crc32(data)])
        latest = self._run(PUSH, transfer, 150, progress)
        if latest.state != SUCCESS:
            raise TransferError(self.describe_error(latest))
        if confirm_refresh:
            if progress is not None:
                progress(IMAGE_BYTES, latest.attempts)
            self._wait_refresh(transfer)
        return latest

    def history(self):
        for _ in range(3):
            transfer = self._new_transfer(self._ready())
            self.target.write32(CONTROL + 12, transfer)
            latest = self._run(HISTORY, transfer, 15)
            if latest.state == SUCCESS:
                break
            if latest.error != ACK_TIMEOUT:
                raise TransferError(self.describe_error(latest))
        else:
            raise TransferError(self.describe_error(latest))
        raw = bytes(self.target.read_memory_block8(IMAGE, 20))
        if raw[0] > 3:
            raise TransferError("价签返回了无效的历史图片数量。")
        return [HistoryEntry(*struct.unpack_from("<HI", raw, 2 + 6 * index))
                for index in range(raw[0])]

    def restore(self, entry):
        transfer = self._new_transfer(self._ready(), entry.image_id)
        self.target.write_memory_block32(CONTROL + 12, [transfer, entry.image_id, entry.crc])
        latest = self._run(RESTORE, transfer, 15)
        if latest.state != SUCCESS:
            raise TransferError(self.describe_error(latest))
        self._wait_refresh(transfer)
        return latest

    def query(self, transfer, allow_no_ack=False):
        if not 1 <= transfer <= 65535:
            raise ValueError("传输号必须在 1 到 65535 之间。")
        self._ready()
        self.target.write32(CONTROL + 12, transfer)
        latest = self._run(QUERY, transfer, 15)
        if latest.state == SUCCESS:
            return latest.phase
        if allow_no_ack and (latest.error == ACK_TIMEOUT or latest.ack == 6):
            return None
        raise TransferError(self.describe_error(latest))

    def _firmware_ready(self):
        latest = self._ready()
        if not latest.reserved1 & FEATURE_OTA:
            raise TransferError("nRF51822 需要先刷入支持固件 OTA 的发送程序。")
        return latest

    def firmware_status(self, allow_no_ack=False):
        transfer = self._new_transfer(self._firmware_ready())
        self.target.write32(CONTROL + 12, transfer)
        latest = self._run(FW_STATUS, transfer, 15)
        if latest.state != SUCCESS:
            if allow_no_ack and (latest.error == ACK_TIMEOUT or latest.ack == 6):
                return None
            if latest.error == 4 and latest.ack == 1:
                raise TransferError("价签还未安装支持 OTA 的固件。")
            raise TransferError(self.describe_error(latest, FW_BYTES))
        raw = bytes(self.target.read_memory_block8(IMAGE, 20))
        state, transfer_id, crc, received = struct.unpack_from("<BxHIH", raw)
        if state > FW_FAILED or received > FW_BYTES or (state and not transfer_id):
            raise TransferError("价签返回了无效的固件更新状态。")
        return FirmwareStatus(state, transfer_id, crc, received)

    def _firmware_command(self, command, transfer, data, timeout, *, crc=0, offset=0, progress=None):
        self._firmware_ready()
        for start in range(0, len(data), 512):
            self.target.write_memory_block8(IMAGE + start, list(data[start:start + 512]))
        self.target.write_memory_block32(CONTROL + 12, [transfer, len(data), crc])
        self.target.write32(CONTROL + 56, offset)
        return self._run(command, transfer, timeout, progress)

    def firmware_update(self, data, key, progress=None):
        validate_firmware(data)
        status_before = self.firmware_status()
        if status_before.state == FW_PENDING:
            raise TransferError("价签正在安装上一次固件，请先查询安装结果。")
        transfer = self._new_transfer(self._firmware_ready(), status_before.transfer_id)
        crc = zlib.crc32(data)
        begin, commit = firmware_tags(key, transfer, crc, data)

        latest = self._firmware_command(FW_BEGIN, transfer, begin, 15, crc=crc)
        if latest.state != SUCCESS:
            raise TransferError(self.describe_error(latest, FW_BYTES))

        attempts = 0
        for offset in range(0, len(data), FW_CHUNK_BYTES):
            chunk = data[offset:offset + FW_CHUNK_BYTES]

            def report(amount, tried):
                if progress is not None:
                    progress(offset + amount, attempts + tried)

            latest = self._firmware_command(FW_DATA, transfer, chunk, 360,
                                            offset=offset, progress=report)
            if latest.state != SUCCESS:
                raise TransferError(self.describe_error(latest, FW_BYTES, offset))
            attempts += latest.attempts

        latest = self._firmware_command(FW_COMMIT, transfer, commit, 25)
        if latest.state != SUCCESS and latest.error != ACK_TIMEOUT:
            raise TransferError(self.describe_error(latest, FW_BYTES, FW_BYTES))
        return self._wait_firmware(transfer, crc, commit if latest.error == ACK_TIMEOUT else None)

    def _wait_firmware(self, transfer, crc, retry_tag):
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            status = self.firmware_status(allow_no_ack=True)
            if status is not None and status.transfer_id == transfer and status.crc == crc:
                if status.state == FW_INSTALLED:
                    return status
                if status.state in (FW_ROLLED_BACK, FW_FAILED):
                    reason = "已回退至原固件" if status.state == FW_ROLLED_BACK else "安装失败"
                    raise TransferError(f"固件更新{reason}（传输号 {transfer}）。")
                if (retry_tag is not None and status.state == FW_RECEIVING and
                        status.received == FW_BYTES):
                    latest = self._firmware_command(FW_COMMIT, transfer, retry_tag, 25)
                    retry_tag = None
                    if latest.state != SUCCESS and latest.error != ACK_TIMEOUT:
                        raise TransferError(self.describe_error(latest, FW_BYTES, FW_BYTES))
            time.sleep(1)
        raise TransferError(f"未能确认固件安装结果（传输号 {transfer}）。请重新查询固件状态。")

    @staticmethod
    def describe_error(latest, total=IMAGE_BYTES, offset=0):
        text = ERRORS.get(latest.error, f"未知错误 {latest.error}")
        if latest.error == 4 and latest.ack in REMOTE_ERRORS:
            text += f"（{REMOTE_ERRORS[latest.ack]}）"
        return f"{text}。已接收 {offset + latest.progress}/{total} B，最近操作 {latest.last_op}。"


@contextmanager
def connect(probe=None, frequency=100_000):
    from pyocd.core.helpers import ConnectHelper
    from pyocd.core.target import Target

    session = ConnectHelper.session_with_chosen_probe(
        unique_id=probe, target_override="nrf51822", no_config=True,
        blocking=False, connect_mode="attach", auto_unlock=False,
        resume_on_disconnect=False, frequency=frequency,
        options={"cache.enable_memory": False},
    )
    if session is None:
        raise TransferError("没有找到 CMSIS-DAP。请检查合宙 DAPLink 和 nRF51822。")
    with session:
        target = session.target
        if target.get_state() == Target.State.HALTED:
            raise TransferError("nRF51822 已暂停。请复位后重试。")
        yield Link(target)
