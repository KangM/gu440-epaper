#ifndef IMAGE_UPDATE_PROTOCOL_H
#define IMAGE_UPDATE_PROTOCOL_H

/* Shared CC2510 / nRF51822 wire format. Multibyte fields are little-endian. */
#define IMG_WIDTH 104u
#define IMG_HEIGHT 212u
#define IMG_PLANE_BYTES 2756u
#define IMG_TOTAL_BYTES 5512u
#define IMG_FRAME_BYTES 32u
#define IMG_MAGIC_BYTES 4u
#define IMG_REQUEST_MAGIC "EPD1"
#define IMG_REPLY_MAGIC "ACK1"
#define IMG_OP_OFFSET 4u
#define IMG_STATUS_OFFSET 5u
#define IMG_ID_OFFSET 6u
#define IMG_POSITION_OFFSET 8u
#define IMG_PAYLOAD_OFFSET 10u
#define IMG_PAYLOAD_BYTES 20u
#define IMG_CRC_OFFSET 30u

/* The NTAG I²C mailbox is 64 bytes, so an NFC frame can carry the same header
   and trailer with a much wider payload. The transport accepts either width
   and tells the dispatcher which one the phone used; the radio link keeps the
   32-byte frame it shares with the nRF51822 sender. */
#define NFC_FRAME_BYTES 64u
#define NFC_PAYLOAD_BYTES 52u
#define IMG_PAYLOAD_MAX NFC_PAYLOAD_BYTES

#define IMG_OP_BEGIN 1u
#define IMG_OP_DATA 2u
#define IMG_OP_COMMIT 3u
#define IMG_OP_STATUS 4u
#define IMG_OP_READ 5u
#define IMG_OP_INFO 6u
#define IMG_OP_HISTORY 7u
#define IMG_OP_RESTORE 8u
#define IMG_OP_FW_BEGIN 9u
#define IMG_OP_FW_DATA 10u
#define IMG_OP_FW_COMMIT 11u
#define IMG_OP_FW_STATUS 12u
#define IMG_OP_SETTINGS 13u
#define IMG_FW_BYTES 0x5800u
#define IMG_FW_EMPTY 0u
#define IMG_FW_RECEIVING 1u
#define IMG_FW_PENDING 2u
#define IMG_FW_INSTALLED 3u
#define IMG_FW_ROLLED_BACK 4u
#define IMG_FW_FAILED 5u
#define IMG_HISTORY_LIMIT 3u
#define IMG_HISTORY_ENTRY_BYTES 6u

/* Half refresh. BEGIN payload byte 6 carries a hold time in units of 100 ms and
   byte 7 carries IMG_HOLD_MAGIC; without the handshake the value is ignored and
   the panel runs the full waveform. The hold time is not stored, so it must be
   sent with every BEGIN and resets to a full refresh on power loss. */
#define IMG_HOLD_MAGIC 0x5au
#define IMG_HOLD_UNIT_MS 100u
#define IMG_HOLD_MAX 245u

/* SETTINGS (13): position 0 reads the light settings back, position 1 writes
   them. The reply always carries the settings actually in effect, so the app
   shows what the tag really took rather than what it asked for. Payload:
     +0 flags   bit0 light on, bit1 colour ring, bit2 white indicator
     +1 brightness 0..100 %
     +2 red, +3 green, +4 blue 0..100 % (used when the ring is off)
     +5 ring step in units of 10 ms (2..100, so 1.9 s .. 96 s per lap)
     +6, +7 reserved, zero
   Stored in the external NOR at 0xA000, the first sector past the five image
   slots, so the choice survives a battery swap. */
#define IMG_SETTINGS_BYTES 8u
#define IMG_LIGHT_ON 0x01u
#define IMG_LIGHT_RING 0x02u
#define IMG_LIGHT_WHITE 0x04u

#define IMG_OK 0u
#define IMG_BAD_ARGUMENT 1u
#define IMG_WRONG_STATE 2u
#define IMG_WRONG_OFFSET 3u
#define IMG_STORAGE_ERROR 4u
#define IMG_CRC_ERROR 5u
#define IMG_BUSY 6u
#define IMG_AUTH_ERROR 7u

#define IMG_PHASE_IDLE 0u
#define IMG_PHASE_RECEIVING 1u
#define IMG_PHASE_COMMITTED 2u
#define IMG_PHASE_REFRESHED 3u
#define IMG_PHASE_REFRESH_FAILED 4u

/* CRC16/CCITT-FALSE over the bytes before the trailer, initialized with 0xffff,
 * polynomial 0x1021. The radio frame puts the trailer at byte 30, the NFC frame
 * at byte 62.
 * BEGIN payload: CRC32/IEEE of all 5512 bytes followed by uint16 size.
 * STATUS reply payload: phase at +0. Other bytes are reserved.
 * READ reply payload: active image bytes at the requested offset, zero padded.
 * INFO reply payload: active image CRC32, uint16 size, uint16 committed ID,
 * at offset 0. READ binds to that image by using the committed ID.
 * HISTORY reply payload: uint8 count, uint8 reserved, then up to three
 * entries ordered newest first, each with uint16 archived ID and CRC32.
 * RESTORE request uses a new transfer ID, position 0 and the archived ID
 * and CRC32 at payload offsets 0 and 2. Successful RESTORE commits the image.
 * FW_BEGIN carries the application CRC32 followed by a 16-byte AES-CMAC.
 * FW_DATA carries application bytes at the specified position. FW_COMMIT at
 * IMG_FW_BYTES carries the 16-byte authenticated image tag.
 * FW_STATUS replies with state, a reserved byte, update ID, CRC32 and offset.
 * The black plane precedes the red plane, MSB first within each byte. A 1
 * deposits ink. Each row is 13 bytes in portrait order. */
#endif
