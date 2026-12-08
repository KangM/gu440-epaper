package epaper.image;

import android.nfc.TagLostException;
import android.nfc.tech.NfcA;
import android.os.SystemClock;

import java.io.IOException;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.zip.CRC32;

final class TagImageTransfer {
    static final int IMAGE_BYTES = 5512;
    /* The NTAG I²C mailbox is 64 bytes, so one frame can carry a 52-byte slice:
       10 header bytes plus a 2-byte CRC leave the rest for payload. */
    static final int BLOCK_BYTES = 52;
    private static final int FRAME_BYTES = 64;
    private static final int CRC_INDEX = FRAME_BYTES - 2;
    private static final int MAILBOX_BYTES = 64;
    private static final int REQUIRED_TRANSCEIVE = 67;
    private static final int OP_BEGIN = 1;
    private static final int OP_DATA = 2;
    private static final int OP_COMMIT = 3;
    private static final int OP_READ = 5;
    private static final int OP_INFO = 6;
    private static final int OP_HISTORY = 7;
    private static final int OP_RESTORE = 8;
    private static final int OP_SETTINGS = 13;
    /* Payload layout of IMG_OP_SETTINGS, see image_protocol.h. */
    static final int SETTINGS_BYTES = 8;
    static final int LIGHT_ON = 0x01;
    static final int LIGHT_RING = 0x02;
    static final int LIGHT_WHITE = 0x04;
    private static final int RESULT_WRONG_STATE = 2;
    private static final int RESULT_BUSY = 6;
    private static final int NC_INDEX = 0;
    private static final int NS_INDEX = 6;
    private static final int MODE_MASK = 0x41;
    private static final int RF_TO_MCU = 0x41;
    private static final int MCU_TO_RF = 0x40;
    private static final int SRAM_I2C_READY = 0x10;
    private static final int SRAM_RF_READY = 0x08;
    private static final int WAKE_TIMEOUT_MS = 12000;
    private static final int FRAME_TIMEOUT_MS = 1150;
    private static final int FLASH_TIMEOUT_MS = 4000;
    private static final int FRAME_TRIES = 3;
    /* Reading 64 bytes over the 50 kHz I²C side plus a NOR page program takes
       roughly 25 ms. Waiting that out beats re-reading the status registers
       four times through the NFC stack. */
    private static final int SETTLE_MS = 26;
    private static final int POLL_MS = 6;
    private static final int HISTORY_LIMIT = 3;
    private static final SecureRandom RANDOM = new SecureRandom();
    private static final byte[] REQUEST_MAGIC = {'E', 'P', 'D', '1'};
    private static final byte[] ACK_MAGIC = {'A', 'C', 'K', '1'};
    private static final byte[] NO_DATA = new byte[0];

    enum Operation {
        READ, WRITE, HISTORY, RESTORE, SETTINGS
    }

    static final class HistoryEntry {
        final int id;
        final long crc;

        HistoryEntry(int id, long crc) {
            this.id = id;
            this.crc = crc;
        }
    }

    static final class Result {
        final byte[] image;
        final HistoryEntry[] history;
        /* Settings the tag reports as in effect after a SETTINGS exchange. */
        final byte[] settings;

        Result(byte[] image, HistoryEntry[] history) {
            this(image, history, null);
        }

        Result(byte[] image, HistoryEntry[] history, byte[] settings) {
            this.image = image;
            this.history = history;
            this.settings = settings;
        }
    }

    interface Progress {
        boolean active();
        void changed(int offset);
    }

    static final class Interrupted extends IOException {
        Interrupted() {
            super("操作已取消。");
        }
    }

    static final class Rejected extends IOException {
        final int code;

        Rejected(int code) {
            this(code, rejectionMessage(code));
        }

        Rejected(int code, String message) {
            super(message);
            this.code = code;
        }
    }

    final Operation operation;
    private final byte[] image;
    /* Milliseconds into the waveform to stop at, 0 for a full refresh. */
    private final int holdMs;
    private final HistoryEntry entry;
    private final int queryId;
    private long imageCrc;
    private int imageId;
    private int position;
    private boolean waitingForWake;
    private boolean opened;
    private boolean restarted;

    TagImageTransfer(byte[] data) {
        this(data, 0);
    }

    TagImageTransfer(byte[] data, int holdMs) {
        this(data == null ? Operation.READ : Operation.WRITE, data, null, holdMs);
    }

    static TagImageTransfer history() {
        return new TagImageTransfer(Operation.HISTORY, null, null, 0);
    }

    static TagImageTransfer restore(HistoryEntry entry) {
        return new TagImageTransfer(Operation.RESTORE, null, entry, 0);
    }

    /* One shot exchange: position 1 writes, the reply echoes what the tag kept. */
    static TagImageTransfer settings(byte[] payload) {
        return new TagImageTransfer(Operation.SETTINGS, payload, null, 0);
    }

    /* Position 0 reads the settings the tag currently has in effect. */
    static TagImageTransfer settings() {
        return new TagImageTransfer(Operation.SETTINGS, null, null, 0);
    }

    private TagImageTransfer(Operation operation, byte[] data, HistoryEntry entry, int holdMs) {
        this.operation = operation;
        this.entry = entry;
        this.holdMs = Math.max(0, Math.min(30000, holdMs));
        int id = RANDOM.nextInt(0xffff) + 1;
        queryId = entry != null && id == entry.id ? id % 0xffff + 1 : id;
        image = operation == Operation.READ ? new byte[IMAGE_BYTES] : data;
        if (operation == Operation.WRITE) {
            imageId = queryId;
            imageCrc = crc32(image);
        }
    }

    boolean isWriting() {
        return operation == Operation.WRITE;
    }

    boolean transfersImage() {
        return operation == Operation.READ || operation == Operation.WRITE;
    }

    Result run(NfcA nfc, Progress progress) throws IOException {
        if (nfc.getMaxTransceiveLength() < REQUIRED_TRANSCEIVE) {
            throw new UnsupportedOperationException("手机的 NFC 单次传输长度不足 67 字节。");
        }
        nfc.setTimeout(140);
        // A retap may find the receiver asleep even when a transfer can resume.
        waitingForWake = true;
        if (operation == Operation.HISTORY) {
            return new Result(null, readHistory(nfc, progress));
        }
        if (operation == Operation.RESTORE) {
            restoreHistory(nfc, progress);
            return new Result(null, null);
        }
        if (operation == Operation.SETTINGS) {
            boolean write = image != null;
            byte[] reply = exchangeWhenReady(nfc,
                    makeRequest(OP_SETTINGS, queryId, write ? 1 : 0,
                            write ? image : NO_DATA, 0, write ? SETTINGS_BYTES : 0),
                    progress);
            return new Result(null, null,
                    Arrays.copyOfRange(reply, 10, 10 + SETTINGS_BYTES));
        }
        for (;;) {
            try {
                if (isWriting()) {
                    writeImage(nfc, progress);
                } else {
                    readImage(nfc, progress);
                }
                return new Result(image, null);
            } catch (Rejected error) {
                if (error.code != RESULT_WRONG_STATE || !opened || restarted) {
                    throw error;
                }
                // A prolonged separation can expire a staged image or allow a newer commit.
                opened = false;
                position = 0;
                restarted = true;
                progress.changed(0);
            }
        }
    }

    private void openWrite(NfcA nfc, Progress progress) throws IOException {
        /* Byte 6 is the half-refresh hold time in 100 ms units, byte 7 is the
           handshake the firmware requires before it will honour it. One byte
           keeps the feature inside the OTA build's remaining ROM. */
        byte[] data = new byte[8];
        store32(data, 0, imageCrc);
        store16(data, 4, IMAGE_BYTES);
        data[6] = (byte) Math.min(245, Math.max(0, holdMs / 100));
        data[7] = (byte) 0x5a;
        exchangeWhenReady(nfc, makeRequest(OP_BEGIN, imageId, 0, data, 0, data.length), progress);
    }

    private byte[] exchangeWhenReady(NfcA nfc, byte[] request, Progress progress)
            throws IOException {
        for (int attempt = 0; ; ++attempt) {
            try {
                return exchange(nfc, request, progress);
            } catch (Rejected error) {
                if (error.code != RESULT_BUSY || attempt >= 4) {
                    throw error;
                }
                assertActive(progress);
                SystemClock.sleep(120);
            }
        }
    }

    private HistoryEntry[] readHistory(NfcA nfc, Progress progress) throws IOException {
        byte[] request = makeRequest(OP_HISTORY, queryId, 0, NO_DATA, 0, 0);
        byte[] reply = exchangeWhenReady(nfc, request, progress);
        int count = reply[10] & 0xff;
        if (count > HISTORY_LIMIT) {
            throw new IOException("价签返回的历史图片数无效。");
        }
        HistoryEntry[] history = new HistoryEntry[count];
        for (int i = 0; i < count; ++i) {
            int offset = 12 + 6 * i;
            int id = read16(reply, offset);
            if (id == 0) {
                throw new IOException("价签返回的历史图片编号无效。");
            }
            history[i] = new HistoryEntry(id, read32(reply, offset + 2));
        }
        return history;
    }

    private void restoreHistory(NfcA nfc, Progress progress) throws IOException {
        byte[] data = new byte[6];
        store16(data, 0, entry.id);
        store32(data, 2, entry.crc);
        byte[] request = makeRequest(OP_RESTORE, queryId, 0, data, 0, data.length);
        try {
            exchangeWhenReady(nfc, request, progress);
        } catch (Rejected error) {
            if (error.code == RESULT_WRONG_STATE) {
                throw new IOException("这张图片已不在价签历史中，请重新读取历史。", error);
            }
            throw error;
        }
    }

    private void writeImage(NfcA nfc, Progress progress) throws IOException {
        if (!opened) {
            openWrite(nfc, progress);
            opened = true;
        }
        while (position < IMAGE_BYTES) {
            int count = Math.min(BLOCK_BYTES, IMAGE_BYTES - position);
            exchange(nfc, makeRequest(OP_DATA, imageId, position, image, position, count),
                    progress);
            position += count;
            progress.changed(position);
        }
        exchange(nfc, makeRequest(OP_COMMIT, imageId, IMAGE_BYTES, image, 0, 0), progress);
    }

    private void readImage(NfcA nfc, Progress progress) throws IOException {
        if (!opened) {
            byte[] info = exchange(nfc, makeRequest(OP_INFO, queryId, 0, image, 0, 0),
                    progress);
            imageCrc = read32(info, 10);
            imageId = read16(info, 16);
            if (read16(info, 14) != IMAGE_BYTES || imageId == 0) {
                throw new IllegalStateException("价签报告的图像格式不匹配。");
            }
            opened = true;
        }
        while (position < IMAGE_BYTES) {
            byte[] reply = exchange(nfc, makeRequest(OP_READ, imageId, position, image, 0, 0),
                    progress);
            int count = Math.min(BLOCK_BYTES, IMAGE_BYTES - position);
            System.arraycopy(reply, 10, image, position, count);
            position += count;
            progress.changed(position);
        }
        if (crc32(image) != imageCrc) {
            throw new IllegalStateException("读回的整图 CRC32 不匹配。");
        }
    }

    private byte[] exchange(NfcA nfc, byte[] frame, Progress progress) throws IOException {
        byte[] writeCommand = new byte[REQUIRED_TRANSCEIVE];
        writeCommand[0] = (byte) 0xa6;
        writeCommand[1] = (byte) 0xf0;
        writeCommand[2] = (byte) 0xff;
        System.arraycopy(frame, 0, writeCommand, 3, FRAME_BYTES);

        IOException lastError = null;
        int op = frame[4] & 0xff;
        int timeout = op == OP_COMMIT || op == OP_RESTORE || op == OP_SETTINGS
                ? FLASH_TIMEOUT_MS : FRAME_TIMEOUT_MS;
        for (int attempt = 0; attempt < FRAME_TRIES; ++attempt) {
            long deadline = SystemClock.elapsedRealtime() +
                    (waitingForWake ? WAKE_TIMEOUT_MS : timeout);
            boolean sent = false;
            int settle = POLL_MS;
            while (SystemClock.elapsedRealtime() < deadline) {
                assertActive(progress);
                byte[] reply = null;
                try {
                    byte[] regs = fastRead(nfc, 0xec, 0xed, 8);
                    int mode = regs[NC_INDEX] & MODE_MASK;
                    int status = regs[NS_INDEX] & 0xff;
                    if (mode == MCU_TO_RF && (status & SRAM_RF_READY) != 0) {
                        reply = fastRead(nfc, 0xf0, 0xff, MAILBOX_BYTES);
                    } else if (!sent && mode == RF_TO_MCU && (status & SRAM_I2C_READY) == 0) {
                        if (waitingForWake) {
                            waitingForWake = false;
                            deadline = SystemClock.elapsedRealtime() + timeout;
                        }
                        // An IOException at this point does not prove the write failed.
                        // Look for the reply before retrying this exact frame.
                        sent = true;
                        settle = SETTLE_MS;
                        byte[] ack = nfc.transceive(writeCommand);
                        if (ack.length != 0 && (ack.length != 1 || (ack[0] & 0x0f) != 0x0a)) {
                            lastError = new IOException("NFC 端未确认 SRAM 写入。");
                            break;
                        }
                    }
                } catch (TagLostException lost) {
                    throw lost;
                } catch (IOException retryable) {
                    lastError = retryable;
                }
                if (reply != null && validReply(frame, reply)) {
                    waitingForWake = false;
                    int status = reply[5] & 0xff;
                    if (status != 0) {
                        /* Code 4 on SETTINGS is not a rejection of the frame: the
                           light already changed, only the NOR copy failed. */
                        throw op == OP_SETTINGS && status == 4
                                ? new Rejected(status, "灯光已按新设置生效，但没能写入闪存，断电后会恢复默认值。")
                                : new Rejected(status);
                    }
                    return reply;
                }
                SystemClock.sleep(settle);
                settle = POLL_MS;
            }
            if (waitingForWake) {
                throw new IOException("等待价签唤醒超时，请保持贴近已供电的价签。", lastError);
            }
        }
        throw new IOException("没有收到价签固件的有效回应。", lastError);
    }

    private static byte[] fastRead(NfcA nfc, int start, int end, int length) throws IOException {
        byte[] data = nfc.transceive(new byte[]{0x3a, (byte) start, (byte) end});
        if (data.length != length) {
            throw new IOException("NFC 返回长度不正确。");
        }
        return data;
    }

    private static void assertActive(Progress p) throws Interrupted {
        if (!p.active()) {
            throw new Interrupted();
        }
    }

    private static byte[] makeRequest(int op, int id, int position,
                                      byte[] data, int start, int count) {
        byte[] frame = Arrays.copyOf(REQUEST_MAGIC, FRAME_BYTES);
        frame[4] = (byte) op;
        store16(frame, 6, id);
        store16(frame, 8, position);
        System.arraycopy(data, start, frame, 10, count);
        store16(frame, CRC_INDEX, crc16(frame));
        return frame;
    }

    private static boolean validReply(byte[] request, byte[] reply) {
        for (int i = 0; i < ACK_MAGIC.length; ++i) {
            if (reply[i] != ACK_MAGIC[i]) {
                return false;
            }
        }
        if (reply[4] != request[4] || read16(reply, 6) != read16(request, 6) ||
            read16(reply, 8) != read16(request, 8) || read16(reply, CRC_INDEX) != crc16(reply)) {
            return false;
        }
        for (int i = FRAME_BYTES; i < MAILBOX_BYTES; ++i) {
            if (reply[i] != 0) {
                return false;
            }
        }
        return true;
    }

    private static int crc16(byte[] frame) {
        int crc = 0xffff;
        for (int i = 0; i < CRC_INDEX; ++i) {
            crc ^= (frame[i] & 0xff) << 8;
            for (int bit = 0; bit < 8; ++bit) {
                crc = ((crc << 1) ^ ((crc & 0x8000) != 0 ? 0x1021 : 0)) & 0xffff;
            }
        }
        return crc;
    }

    private static long crc32(byte[] data) {
        CRC32 crc = new CRC32();
        crc.update(data, 0, data.length);
        return crc.getValue();
    }

    private static int read16(byte[] buffer, int index) {
        return (buffer[index] & 0xff) | ((buffer[index + 1] & 0xff) << 8);
    }

    private static long read32(byte[] buffer, int index) {
        return read16(buffer, index) | ((long) read16(buffer, index + 2) << 16);
    }

    private static void store16(byte[] buffer, int index, int value) {
        buffer[index] = (byte) value;
        buffer[index + 1] = (byte) (value >> 8);
    }

    private static void store32(byte[] buffer, int index, long value) {
        store16(buffer, index, (int) value);
        store16(buffer, index + 2, (int) (value >> 16));
    }

    private static String rejectionMessage(int status) {
        switch (status) {
            case 1:
                return "价签不支持这条图片命令。";
            case RESULT_WRONG_STATE:
                return "价签暂无可读取的已保存图片，或传输状态已过期。";
            case 3:
                return "价签收到的分块位置不匹配，请重新开始。";
            case 4:
                return "价签拒绝存储或读取这一块数据。";
            case 5:
                return "价签校验整图失败，请重新传图。";
            case RESULT_BUSY:
                return "价签正在处理另一次更新，请稍后再试。";
            default:
                return "价签报告未知状态 " + status + "。";
        }
    }
}
