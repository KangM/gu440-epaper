#include "../image_protocol.h"
#include "dispatch.h"
#include "image_store.h"
#include "panel.h"
#ifdef IMAGE_ENABLE_LED
#include "settings.h"
#endif
#ifdef IMAGE_ENABLE_OTA
#include "ota.h"
#endif

static uint16_t get16(const __xdata uint8_t *source)
{
    return (uint16_t)source[0] | ((uint16_t)source[1] << 8);
}

/* The active frame width. NFC may hand over a 64-byte frame with a 52-byte
   payload; the radio link stays on the 32-byte frame. */
static uint8_t frame_payload = IMG_PAYLOAD_BYTES;
static uint8_t frame_crc = IMG_CRC_OFFSET;

static uint32_t get32(const __xdata uint8_t *source)
{
    uint16_t low = get16(source);
    return (uint32_t)low | ((uint32_t)get16(source + 2) << 16);
}

static void put16(__xdata uint8_t *dest, uint16_t value)
{
    dest[0] = (uint8_t)value;
    dest[1] = (uint8_t)(value >> 8);
}

static void put32(__xdata uint8_t *dest, uint32_t value)
{
    put16(dest, (uint16_t)value);
    put16(dest + 2, (uint16_t)(value >> 16));
}

static uint16_t crc16(const __xdata uint8_t *frame)
{
    uint16_t crc = 0xffffu;
    uint8_t i;
    uint8_t bit;

    for (i = 0; i < frame_crc; ++i) {
        crc ^= (uint16_t)frame[i] << 8;
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) :
                                   (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static uint8_t block_length(uint16_t position)
{
    uint16_t remaining;
    if (position >= IMG_TOTAL_BYTES || position % frame_payload) {
        return 0;
    }
    remaining = IMG_TOTAL_BYTES - position;
    return remaining < frame_payload ? (uint8_t)remaining : frame_payload;
}

static uint8_t history_reply(__xdata uint8_t *response)
{
    uint8_t index;
    __xdata uint16_t id;
    __xdata uint32_t crc;
    __xdata uint8_t *entry = response + 2;

    if (!image_history_ready()) {
        return IMG_STORAGE_ERROR;
    }
    for (index = 0; index < IMG_HISTORY_LIMIT; ++index) {
        if (!image_history_info(index, &id, &crc)) {
            break;
        }
        put16(entry, id);
        put32(entry + 2, crc);
        entry += IMG_HISTORY_ENTRY_BYTES;
    }
    response[0] = index;
    return IMG_OK;
}

static uint8_t process(const __xdata uint8_t *request, __xdata uint8_t *response)
{
    uint8_t op = request[IMG_OP_OFFSET];
    uint16_t id = get16(request + IMG_ID_OFFSET);
    uint16_t position = get16(request + IMG_POSITION_OFFSET);
    const __xdata uint8_t *data = request + IMG_PAYLOAD_OFFSET;
    uint8_t length;
    __xdata uint16_t active_id;
    __xdata uint32_t active_crc;

    if (!id || request[IMG_STATUS_OFFSET]) {
        return IMG_BAD_ARGUMENT;
    }
#ifdef IMAGE_ENABLE_OTA
    if (op >= IMG_OP_FW_BEGIN && op <= IMG_OP_FW_STATUS) {
        return ota_process(op, id, position, data, response);
    }
    if (ota_busy()) {
        return IMG_BUSY;
    }
#endif
    switch (op) {
    case IMG_OP_BEGIN:
        if (position || get16(data + 4) != IMG_TOTAL_BYTES) {
            return IMG_BAD_ARGUMENT;
        }
#ifndef IMAGE_ENABLE_OTA
        /* Byte 6 holds a half-refresh time in units of 100 ms, but only when
           byte 7 carries the handshake. The radio link and every app built
           before the grey experiment leave those bytes zero, so they keep the
           normal full refresh. */
        panel_hold = (frame_payload >= 8u && data[7] == IMG_HOLD_MAGIC) ?
                     data[6] : 0u;
#endif
        return image_begin(id, get32(data));
    case IMG_OP_DATA:
        length = block_length(position);
        return length ? image_data(id, position, data, length) : IMG_BAD_ARGUMENT;
    case IMG_OP_COMMIT:
        return position == IMG_TOTAL_BYTES ? image_commit(id) : IMG_BAD_ARGUMENT;
    case IMG_OP_STATUS:
        if (position) {
            return IMG_BAD_ARGUMENT;
        }
        return image_status(id, response);
    case IMG_OP_READ:
        length = block_length(position);
        if (!length) {
            return IMG_BAD_ARGUMENT;
        }
        if (!image_info(&active_id, &active_crc) || active_id != id) {
            return IMG_WRONG_STATE;
        }
        return image_read(position, response, length) ? IMG_OK : IMG_STORAGE_ERROR;
    case IMG_OP_INFO:
        if (position) {
            return IMG_BAD_ARGUMENT;
        }
        if (!image_info(&active_id, &active_crc)) {
            return IMG_WRONG_STATE;
        }
        put32(response, active_crc);
        put16(response + 4, IMG_TOTAL_BYTES);
        put16(response + 6, active_id);
        return IMG_OK;
    case IMG_OP_HISTORY:
        return position ? IMG_BAD_ARGUMENT : history_reply(response);
    case IMG_OP_RESTORE:
        return position || !get16(data) ? IMG_BAD_ARGUMENT :
               image_history_restore(id, get16(data), get32(data + 2));
    case IMG_OP_SETTINGS:
        if (position > 1u) {
            return IMG_BAD_ARGUMENT;
        }
#ifdef IMAGE_ENABLE_LED
        /* Position 0 reads back, 1 writes. The reply always reports what is
           actually in effect, so the app never guesses what the tag took. */
        if (position && !settings_apply(data)) {
            settings_dump(response);
            return IMG_STORAGE_ERROR;
        }
        settings_dump(response);
        return IMG_OK;
#else
        return IMG_BAD_ARGUMENT;
#endif
    default:
        return IMG_BAD_ARGUMENT;
    }
}

uint8_t image_dispatch_sized(const __xdata uint8_t *request, __xdata uint8_t *reply,
                             uint8_t payload_bytes, uint8_t crc_offset)
{
    static const __code uint8_t request_magic[] = IMG_REQUEST_MAGIC;
    static const __code uint8_t reply_magic[] = IMG_REPLY_MAGIC;
    uint8_t i;

    frame_payload = payload_bytes;
    frame_crc = crc_offset;
    for (i = 0; i < IMG_MAGIC_BYTES; ++i) {
        if (request[i] != request_magic[i]) {
            return 0;
        }
    }
    if (crc16(request) != get16(request + frame_crc)) {
        return 0;
    }
    for (i = 0; i < IMG_MAGIC_BYTES; ++i) {
        reply[i] = reply_magic[i];
    }
    for (; i < IMG_PAYLOAD_OFFSET; ++i) {
        reply[i] = request[i];
    }
    for (; i < frame_crc; ++i) {
        reply[i] = 0;
    }
    reply[IMG_STATUS_OFFSET] = process(request, reply + IMG_PAYLOAD_OFFSET);
    put16(reply + frame_crc, crc16(reply));
    return 1;
}

uint8_t image_dispatch(const __xdata uint8_t *request, __xdata uint8_t *reply)
{
    return image_dispatch_sized(request, reply, IMG_PAYLOAD_BYTES, IMG_CRC_OFFSET);
}
