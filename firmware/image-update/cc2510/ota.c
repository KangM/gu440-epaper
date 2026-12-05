#include "../image_protocol.h"
#include "hardware.h"
#include "image_store.h"
#include "ota.h"
#include "ota_auth.h"
#include "ota_storage.h"
#include "spi_flash.h"

#include <stddef.h>

__sfr __at (0xc9) OTA_WDCTL;

#define CHUNK_BYTES 128u
#define CANDIDATE_PAYLOAD (OTA_CANDIDATE_BASE + OTA_HEADER_SIZE)
#define ROLLBACK_PAYLOAD (OTA_ROLLBACK_BASE + OTA_HEADER_SIZE)
#define PARTIAL_TIMEOUT_MS 15000u
#define SEALED_TRANSFER_TIMEOUT_MS 45000u
#define RESTART_DELAY_MS 1250u

static const __code uint8_t candidate_magic[] = OTA_CANDIDATE_MAGIC;
static const __code uint8_t rollback_magic[] = OTA_ROLLBACK_MAGIC;
static __xdata uint8_t buffer[CHUNK_BYTES];
static __data uint8_t state;
static __bit restart;
static __data uint16_t transfer_id;
static __data uint16_t next_offset;
static __data uint32_t transfer_crc;
static __data uint16_t activity_at;

/* SDCC mcs51 uses byte alignment and little-endian integers. */
struct ota_record {
    uint8_t magic[4];
    uint16_t id;
    uint16_t length;
    uint32_t crc;
};
_Static_assert(offsetof(struct ota_record, crc) == OTA_RECORD_CRC &&
               sizeof(struct ota_record) == OTA_RECORD_READY, "Unexpected OTA header layout");

#define RECORD (*((__xdata struct ota_record *)buffer))

static uint8_t seal_marker(uint32_t address)
{
    buffer[0] = OTA_MARK_SET;
    return spi_flash_program(address, buffer, 1u) && spi_flash_read(address, buffer, 1u) &&
           buffer[0] == OTA_MARK_SET;
}

static uint8_t write_record(uint32_t base, const __code uint8_t *magic, uint32_t crc)
{
    uint8_t i;
    for (i = 0; i < 4u; ++i) {
        buffer[i] = magic[i];
    }
    RECORD.id = transfer_id;
    RECORD.length = OTA_APP_SIZE;
    RECORD.crc = crc;
    /* The bootloader validates both header/payload pairs before any erase. */
    return spi_flash_program(base, buffer, OTA_RECORD_READY) && seal_marker(base + OTA_RECORD_READY);
}

static uint8_t erase_slot(uint32_t base)
{
    uint16_t offset;
    for (offset = 0; offset < OTA_SLOT_SIZE; offset += SPI_FLASH_SECTOR_BYTES) {
        if (!spi_flash_erase_sector(base + offset)) {
            return 0;
        }
    }
    return 1;
}

static uint8_t backup_app(void)
{
    uint16_t offset;
    uint8_t i;
    uint32_t crc = 0xffffffffUL;
    const __code uint8_t *source;
    if (!erase_slot(OTA_ROLLBACK_BASE)) {
        return 0;
    }
    for (offset = 0; offset < OTA_APP_SIZE; offset += CHUNK_BYTES) {
        source = (const __code uint8_t *)(OTA_APP_BASE + offset);
        for (i = 0; i < CHUNK_BYTES; ++i) {
            buffer[i] = source[i];
        }
        if (!spi_flash_program(ROLLBACK_PAYLOAD + offset, buffer, CHUNK_BYTES) ||
            !spi_flash_read(ROLLBACK_PAYLOAD + offset, buffer, CHUNK_BYTES)) {
            return 0;
        }
        for (i = 0; i < CHUNK_BYTES; ++i) {
            if (buffer[i] != source[i]) {
                return 0;
            }
        }
        crc = image_crc32_update(crc, buffer, CHUNK_BYTES);
    }
    return write_record(OTA_ROLLBACK_BASE, rollback_magic, crc ^ 0xffffffffUL);
}

void ota_trial_feed(void)
{
    if (OTA_WDCTL & 0x08u) {
        OTA_WDCTL = 0xa8u;
        OTA_WDCTL = 0x58u;
    }
}

void ota_init(void)
{
    uint8_t i;
    uint8_t trial = OTA_WDCTL & 0x08u;
    if (spi_flash_open()) {
        if (spi_flash_read(OTA_CANDIDATE_BASE, buffer, OTA_RECORD_SIZE) &&
            buffer[OTA_RECORD_READY] == OTA_MARK_SET &&
            RECORD.length == OTA_APP_SIZE) {
            for (i = 0; i < 4u && buffer[i] == candidate_magic[i]; ++i) {
            }
            if (i == 4u) {
                transfer_id = RECORD.id;
                transfer_crc = RECORD.crc;
                next_offset = OTA_APP_SIZE;
                if (buffer[OTA_RECORD_ROLLED_BACK] == OTA_MARK_SET) {
                    state = IMG_FW_ROLLED_BACK;
                } else if (buffer[OTA_RECORD_FAILED] == OTA_MARK_SET) {
                    state = IMG_FW_FAILED;
                } else if (buffer[OTA_RECORD_CONFIRMED] == OTA_MARK_SET) {
                    state = IMG_FW_INSTALLED;
                } else {
                    state = IMG_FW_PENDING;
                    if (trial && buffer[OTA_RECORD_TRIAL] == OTA_MARK_SET) {
                        seal_marker(OTA_CANDIDATE_BASE + OTA_RECORD_CONFIRMED);
                    }
                }
            }
        }
        spi_flash_close();
    }
    if (trial) {
        /* Watchdog mode ends only at reset. The bootloader checks the marker. */
        for (;;) {
        }
    }
}

void ota_tick(uint16_t now)
{
    uint16_t elapsed = now - activity_at;
    if (restart && elapsed >= RESTART_DELAY_MS) {
        OTA_WDCTL = 0x0bu;
        for (;;) {
        }
    }
    if (state == IMG_FW_RECEIVING &&
        elapsed >= (next_offset == OTA_APP_SIZE ? SEALED_TRANSFER_TIMEOUT_MS : PARTIAL_TIMEOUT_MS)) {
        state = IMG_FW_EMPTY;
        transfer_id = 0;
        transfer_crc = 0;
        next_offset = 0;
    }
}

uint8_t ota_busy(void)
{
    return state == IMG_FW_RECEIVING || state == IMG_FW_PENDING;
}

static uint8_t begin(uint16_t id, const __xdata uint8_t *data)
{
    uint32_t crc = *(const __xdata uint32_t *)data;
    uint8_t erased;
    if (ota_busy() && (state != IMG_FW_RECEIVING || transfer_id != id || transfer_crc != crc)) {
        return IMG_BUSY;
    }
    if (image_receiving() || image_refresh_pending()) {
        return IMG_BUSY;
    }
    if (!ota_authorize_begin(id, crc, data + 4u)) {
        return IMG_AUTH_ERROR;
    }
    if (state == IMG_FW_RECEIVING) {
        activity_at = uptime_ms();
        return IMG_OK;
    }
    if (id == transfer_id && crc == transfer_crc) {
        return IMG_WRONG_STATE;
    }
    if (!spi_flash_open()) {
        return IMG_STORAGE_ERROR;
    }
    erased = erase_slot(OTA_CANDIDATE_BASE);
    spi_flash_close();
    if (!erased) {
        return IMG_STORAGE_ERROR;
    }
    transfer_id = id;
    transfer_crc = crc;
    next_offset = 0;
    state = IMG_FW_RECEIVING;
    activity_at = uptime_ms();
    return IMG_OK;
}

static uint8_t data_block(uint16_t position, const __xdata uint8_t *data)
{
    uint32_t address = CANDIDATE_PAYLOAD + position;
    uint16_t remaining;
    uint8_t length;
    uint8_t status;
    uint8_t i;
    if (state != IMG_FW_RECEIVING) {
        return IMG_WRONG_STATE;
    }
    if (position >= OTA_APP_SIZE || position % IMG_PAYLOAD_BYTES || position > next_offset) {
        return IMG_WRONG_OFFSET;
    }
    remaining = OTA_APP_SIZE - position;
    length = remaining < IMG_PAYLOAD_BYTES ? (uint8_t)remaining : IMG_PAYLOAD_BYTES;
    if (!spi_flash_open()) {
        return IMG_STORAGE_ERROR;
    }
    status = IMG_STORAGE_ERROR;
    if ((position < next_offset || spi_flash_program(address, data, length)) &&
        spi_flash_read(address, buffer, length)) {
        for (i = 0; i < length && buffer[i] == data[i]; ++i) {
        }
        if (i == length) {
            if (position == next_offset) {
                next_offset += length;
            }
            activity_at = uptime_ms();
            status = IMG_OK;
        }
    }
    spi_flash_close();
    return status;
}

static uint8_t commit(const __xdata uint8_t *tag)
{
    uint8_t result = IMG_STORAGE_ERROR;
    if (state == IMG_FW_PENDING) {
        return IMG_OK;
    }
    if (state != IMG_FW_RECEIVING || next_offset != OTA_APP_SIZE) {
        return IMG_WRONG_STATE;
    }
    if (!spi_flash_open()) {
        return IMG_STORAGE_ERROR;
    }
    if (!ota_authorize_image(transfer_id, transfer_crc, tag)) {
        result = IMG_AUTH_ERROR;
    } else if (backup_app() && write_record(OTA_CANDIDATE_BASE, candidate_magic, transfer_crc)) {
        state = IMG_FW_PENDING;
        restart = 1;
        activity_at = uptime_ms();
        result = IMG_OK;
    }
    spi_flash_close();
    return result;
}

uint8_t ota_process(uint8_t op, uint16_t id, uint16_t position,
                    const __xdata uint8_t *data, __xdata uint8_t *response)
{
    if (op == IMG_OP_FW_STATUS && !position) {
        response[0] = state;
        *(__xdata uint16_t *)(response + 2u) = transfer_id;
        *(__xdata uint32_t *)(response + 4u) = transfer_crc;
        *(__xdata uint16_t *)(response + 8u) = next_offset;
        return IMG_OK;
    }
    if (op == IMG_OP_FW_BEGIN && !position) {
        return begin(id, data);
    }
    if (id != transfer_id) {
        return IMG_WRONG_STATE;
    }
    if (op == IMG_OP_FW_DATA) {
        return data_block(position, data);
    }
    if (op == IMG_OP_FW_COMMIT && position == OTA_APP_SIZE) {
        return commit(data);
    }
    return IMG_BAD_ARGUMENT;
}
