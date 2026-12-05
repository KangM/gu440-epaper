#include <stddef.h>

#include "hardware.h"
#include "image_store.h"
#include "spi_flash.h"

/* TI SWRS055G §12.3. The uppermost page holds flash lock bits. */
__sfr __at (0xAB) FWT;
__sfr __at (0xAC) FADDRL;
__sfr __at (0xAD) FADDRH;
__sfr __at (0xAE) FCTL;
__sfr __at (0xC6) FLASH_CLKCON;
__sfr __at (0xC7) FLASH_MEMCTR;

#define ACTIVE_ADDRESS 0x6000u
#define INTERNAL_IMAGE 0xffu
#define STAGING_IMAGE 0u
#define HISTORY_SLOTS (IMG_HISTORY_LIMIT + 1u)
#define EXTERNAL_PAYLOAD 256u
#define COPY_BYTES 128u
#define PAGE_BYTES 1024u
#define SLOT_PAGES 7u
#define FLASH_BUSY 0x80u
#define FLASH_SINGLE_WRITE_BUSY 0x40u
#define FLASH_TRIGGER 18u
#define FLASH_DATA_REGISTER 0xdfafu
#define FLASH_TIMEOUT_TICKS 10156u
#define FLASH_CACHE_DISABLE 0x02u

#define META_GENERATION 4u
#define META_PAYLOAD_CRC 8u
#define META_ID 12u
#define META_LENGTH 14u
#define META_HEADER_CRC 16u
#define META_REFRESH 18u
#define SLOT_MAGIC 0x31474d49UL /* "IMG1", stored little-endian. */

static const __code uint8_t refresh_magic[2] = {0xa5, 0x5a};
static __xdata uint8_t verify_buffer[IMG_PAYLOAD_BYTES];

struct image_record {
    uint32_t generation;
    uint32_t crc;
    uint16_t id;
};

/* The CC2510's 8051 ABI stores the metadata integers little-endian. */
struct disk_record {
    uint32_t magic;
    struct image_record image;
    uint16_t length;
    uint16_t header_crc;
    uint8_t refreshed[2];
};

_Static_assert(offsetof(struct disk_record, image.generation) == META_GENERATION, "Image generation format");
_Static_assert(offsetof(struct disk_record, image.crc) == META_PAYLOAD_CRC, "Image payload CRC format");
_Static_assert(offsetof(struct disk_record, image.id) == META_ID, "Image ID format");
_Static_assert(offsetof(struct disk_record, length) == META_LENGTH, "Image length format");
_Static_assert(offsetof(struct disk_record, header_crc) == META_HEADER_CRC, "Image header CRC format");
_Static_assert(offsetof(struct disk_record, refreshed) == META_REFRESH, "Image refresh marker format");

static __xdata union {
    struct disk_record header;
    uint8_t bytes[COPY_BYTES];
} scratch;
#define write_buffer scratch.bytes

static __xdata struct image_record active;
static __xdata struct image_record staged;
/* Slot zero is reserved for the staged image. */
static __xdata struct image_record history[HISTORY_SLOTS + 1u];
static uint8_t active_phase;
static uint16_t staging_next;
static uint8_t staged_sealed;
static uint8_t storage_loaded;

/* F096 is between the packet error counter and the raw radio input. */
__xdata __at (0xf096) static volatile struct {
    uint8_t signature;
    uint8_t pages;
    uint8_t failure;
    uint8_t fctl;
    uint8_t faddrh;
    uint8_t faddrl;
    uint16_t address;
    uint8_t value;
    uint8_t clkcon;
} erase_report;

extern void flash_start_dma_write(void);
extern void flash_start_erase(void);

static uint16_t header_crc(void)
{
    const __xdata uint8_t *source = write_buffer + META_GENERATION;
    uint16_t crc = 0xffffu;
    uint8_t i;
    uint8_t bit;

    for (i = META_GENERATION; i < META_HEADER_CRC; ++i) {
        crc ^= (uint16_t)*source++ << 8;
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) :
                                   (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint32_t image_crc32_update(uint32_t crc, const __xdata uint8_t *source, uint8_t length)
{
    static const __code uint32_t nibble[16] = {
        0x00000000UL, 0x1db71064UL, 0x3b6e20c8UL, 0x26d930acUL,
        0x76dc4190UL, 0x6b6b51f4UL, 0x4db26158UL, 0x5005713cUL,
        0xedb88320UL, 0xf00f9344UL, 0xd6d6a3e8UL, 0xcb61b38cUL,
        0x9b64c2b0UL, 0x86d3d2d4UL, 0xa00ae278UL, 0xbdbdf21cUL,
    };
    while (length--) {
        uint8_t step = 2;
        crc ^= *source++;
        do {
            crc = (crc >> 4) ^ nibble[(uint8_t)crc & 0x0fu];
        } while (--step);
    }
    return crc;
}

static uint8_t wait_flash(void)
{
    uint16_t start = timer_ticks();
    while (FCTL & (FLASH_BUSY | FLASH_SINGLE_WRITE_BUSY)) {
        if ((uint16_t)(timer_ticks() - start) >= FLASH_TIMEOUT_TICKS) {
            return 0;
        }
    }
    return 1;
}

static uint8_t same_bytes(const volatile __xdata uint8_t *source,
                          const __xdata uint8_t *buffer, uint8_t length)
{
    while (length--) {
        if (*source++ != *buffer++) {
            return 0;
        }
    }
    return 1;
}

static uint8_t report_erase(uint8_t status, uint16_t address, uint8_t value)
{
    erase_report.failure = status;
    erase_report.fctl = FCTL;
    erase_report.faddrh = FADDRH;
    erase_report.faddrl = FADDRL;
    erase_report.address = address;
    erase_report.value = value;
    erase_report.clkcon = FLASH_CLKCON;
    return status == 0;
}

static uint8_t erase_page(uint16_t address)
{
    const volatile __xdata uint8_t *data = (const volatile __xdata uint8_t *)address;
    uint16_t remaining = PAGE_BYTES;
    uint8_t saved_cache;
    uint8_t value;

    if (!wait_flash()) {
        return report_erase(1u, address, 0);
    }
    FADDRH = (uint8_t)(address >> 9);
    FADDRL = 0;
    FWT = 0x2a; /* 26 MHz, TI SWRS055G §12.3.3. */
    saved_cache = FLASH_MEMCTR;
    FLASH_MEMCTR = saved_cache | FLASH_CACHE_DISABLE;
    flash_start_erase();
    FLASH_MEMCTR = saved_cache;
    if (!wait_flash()) {
        return report_erase(2u, address, 0);
    }
    /* Verify the physical page through Flash's XDATA alias. */
    while (remaining--) {
        value = *data;
        if (value != 0xffu) {
            return report_erase(3u, (uint16_t)data, value);
        }
        ++data;
    }
    return 1;
}

static uint8_t erase_active(void)
{
    uint8_t page;
    uint16_t address = ACTIVE_ADDRESS;

    erase_report.signature = 0xe5u;
    erase_report.pages = 0;
    report_erase(0, address, 0xffu);
    for (page = 0; page < SLOT_PAGES; ++page, address += PAGE_BYTES) {
        if (!erase_page(address)) {
            return 0;
        }
        ++erase_report.pages;
    }
    return 1;
}

static uint8_t write_flash(uint16_t address, const __xdata uint8_t *bytes, uint8_t length)
{
    uint16_t word_address;
    uint8_t transferred;

    /* All callers supply an even address and count within the active bank. */
    if (!wait_flash()) {
        return 0;
    }
    word_address = address >> 1;
    FADDRH = (uint8_t)(word_address >> 8);
    FADDRL = (uint8_t)word_address;
    FWT = 0x2a;
    dma_arm(bytes, FLASH_DATA_REGISTER, length, FLASH_TRIGGER);
    flash_start_dma_write();
    transferred = wait_flash() && dma_done();
    dma_abort();
    return transferred && same_bytes((const volatile __xdata uint8_t *)address, bytes, length);
}

static uint16_t external_address(uint8_t slot, uint16_t offset)
{
    return ((uint16_t)slot << 13) + offset;
}

static void read_internal(uint16_t address, __xdata uint8_t *bytes, uint8_t length)
{
    const volatile __xdata uint8_t *source = (const volatile __xdata uint8_t *)address;
    while (length--) {
        *bytes++ = *source++;
    }
}

static uint8_t read_payload(uint8_t slot, uint16_t offset, uint8_t length)
{
    if (slot == INTERNAL_IMAGE) {
        read_internal(ACTIVE_ADDRESS + PAGE_BYTES + offset, write_buffer, length);
        return 1;
    }
    return spi_flash_read(external_address(slot, EXTERNAL_PAYLOAD + offset), write_buffer, length);
}

static uint8_t block_bytes(uint16_t offset)
{
    /* Payload-copy offsets start at zero and advance by COPY_BYTES. */
    return offset < (IMG_TOTAL_BYTES / COPY_BYTES) * COPY_BYTES ? COPY_BYTES :
           IMG_TOTAL_BYTES % COPY_BYTES;
}

static uint8_t check_payload(uint8_t slot, uint32_t expected)
{
    uint16_t offset = 0;
    uint32_t crc = 0xffffffffUL;
    uint8_t length;
    while (offset < IMG_TOTAL_BYTES) {
        length = block_bytes(offset);
        if (!read_payload(slot, offset, length)) {
            return IMG_STORAGE_ERROR;
        }
        crc = image_crc32_update(crc, write_buffer, length);
        offset += length;
    }
    return (crc ^ 0xffffffffUL) == expected ? IMG_OK : IMG_CRC_ERROR;
}

static uint8_t copy_payload(uint8_t source, uint8_t destination)
{
    uint16_t offset = 0;
    uint8_t length;
    while (offset < IMG_TOTAL_BYTES) {
        length = block_bytes(offset);
        if (!read_payload(source, offset, length)) {
            return 0;
        }
        if (destination == INTERNAL_IMAGE) {
            if (!write_flash(ACTIVE_ADDRESS + PAGE_BYTES + offset, write_buffer, length)) {
                return 0;
            }
        } else if (!spi_flash_program(external_address(destination, EXTERNAL_PAYLOAD + offset),
                                      write_buffer, length)) {
            return 0;
        }
        offset += length;
    }
    return 1;
}

static uint8_t matches_external(uint16_t address, const __xdata uint8_t *bytes, uint8_t length)
{
    /* This readback covers metadata and radio data, never payload copies. */
    return spi_flash_read(address, verify_buffer, length) && same_bytes(verify_buffer, bytes, length);
}

static uint8_t program_external(uint16_t address, const __xdata uint8_t *bytes, uint8_t length)
{
    return spi_flash_program(address, bytes, length) && matches_external(address, bytes, length);
}

static void parse_record(__xdata struct image_record *record)
{
    if (scratch.header.magic == SLOT_MAGIC && scratch.header.length == IMG_TOTAL_BYTES &&
        scratch.header.header_crc == header_crc()) {
        *record = scratch.header.image;
    } else {
        record->id = 0;
    }
}

static uint8_t write_record(uint8_t slot, const __xdata struct image_record *record)
{
    uint16_t address;

    scratch.header.magic = SLOT_MAGIC;
    scratch.header.image = *record;
    scratch.header.length = IMG_TOTAL_BYTES;
    scratch.header.header_crc = header_crc();
    if (slot == INTERNAL_IMAGE) {
        return write_flash(ACTIVE_ADDRESS + META_GENERATION, write_buffer + META_GENERATION,
                           META_REFRESH - META_GENERATION) &&
               write_flash(ACTIVE_ADDRESS, write_buffer, META_GENERATION);
    }

    address = external_address(slot, 0);
    /* Seal the record only after the payload and metadata are durable. */
    return program_external(address + META_GENERATION, write_buffer + META_GENERATION,
                            META_REFRESH - META_GENERATION) &&
           program_external(address, write_buffer, META_GENERATION);
}

static uint8_t erase_external(uint8_t slot)
{
    uint16_t address = external_address(slot, 0);
    return spi_flash_erase_sector(address) &&
           spi_flash_erase_sector(address + SPI_FLASH_SECTOR_BYTES);
}

static uint8_t newer(uint32_t first, uint32_t second)
{
    uint32_t delta = first - second;
    return delta && delta < 0x80000000UL;
}

static uint8_t same_record(const __xdata struct image_record *first,
                           const __xdata struct image_record *second)
{
    return same_bytes((const __xdata uint8_t *)first, (const __xdata uint8_t *)second,
                      sizeof(struct image_record));
}

static uint8_t history_slot(uint8_t index)
{
    uint8_t used = 0;
    uint8_t chosen;
    uint8_t slot;
    uint8_t mask;

    if (index >= IMG_HISTORY_LIMIT) {
        return 0;
    }
    do {
        chosen = 0;
        mask = 1;
        for (slot = 1; slot <= HISTORY_SLOTS; ++slot, mask <<= 1) {
            if (!(used & mask) && history[slot].id && !same_record(&history[slot], &active) &&
                (!chosen || newer(history[slot].generation, history[chosen].generation))) {
                chosen = slot;
            }
        }
        if (!chosen || !index--) {
            return chosen;
        }
        used |= (uint8_t)(1u << (chosen - 1u));
    } while (1);
}

static uint8_t archive_active(void)
{
    uint8_t slot;
    uint8_t chosen = 1;
    uint8_t status;

    for (slot = 1; slot <= HISTORY_SLOTS; ++slot) {
        if (history[slot].id && same_record(&history[slot], &active)) {
            /* A reset may interrupt promotion after archiving this image. */
            status = check_payload(slot, active.crc);
            if (status == IMG_OK) {
                return 1;
            }
            if (status == IMG_STORAGE_ERROR) {
                return 0;
            }
            chosen = slot;
            break;
        }
        if (!history[slot].id ||
            (history[chosen].id && newer(history[chosen].generation, history[slot].generation))) {
            chosen = slot;
        }
    }
    history[chosen].id = 0;
    if (!erase_external(chosen) || !copy_payload(INTERNAL_IMAGE, chosen) ||
        check_payload(chosen, active.crc) != IMG_OK || !write_record(chosen, &active)) {
        return 0;
    }
    history[chosen] = active;
    return 1;
}

static void trim_history(void)
{
    uint8_t oldest = 1;
    uint8_t slot;

    for (slot = 1; slot <= HISTORY_SLOTS; ++slot) {
        if (!history[slot].id || same_record(&history[slot], &active)) {
            return;
        }
        if (newer(history[oldest].generation, history[slot].generation)) {
            oldest = slot;
        }
    }
    /* Retire the oldest record after the new active image is durable. The
       fourth physical slot remains available during the next promotion. */
    write_buffer[0] = 0;
    if (program_external(external_address(oldest, 0), write_buffer, 1u)) {
        history[oldest].id = 0;
    }
}

static uint8_t promote_staged(void)
{
    if (active.id && !archive_active()) {
        return 0;
    }
    /* The sealed external source survives loss of power during this copy. */
    active.id = 0;
    if (!erase_active() || !copy_payload(STAGING_IMAGE, INTERNAL_IMAGE) ||
        check_payload(INTERNAL_IMAGE, staged.crc) != IMG_OK ||
        !write_record(INTERNAL_IMAGE, &staged)) {
        return 0;
    }
    active = staged;
    active_phase = IMG_PHASE_COMMITTED;
    staged.id = 0;
    staged_sealed = 0;
    trim_history();
    return 1;
}

static uint8_t load_storage(void)
{
    uint8_t slot;
    uint8_t status;
    for (slot = 1; slot <= HISTORY_SLOTS; ++slot) {
        if (!spi_flash_read(external_address(slot, 0), write_buffer, META_REFRESH)) {
            return 0;
        }
        parse_record(&history[slot]);
    }
    if (!spi_flash_read(external_address(STAGING_IMAGE, 0), write_buffer, META_REFRESH)) {
        return 0;
    }
    parse_record(&staged);
    staged_sealed = 0;
    if (staged.id && (!active.id || newer(staged.generation, active.generation))) {
        status = check_payload(STAGING_IMAGE, staged.crc);
        if (status == IMG_STORAGE_ERROR) {
            return 0;
        }
        staged_sealed = status == IMG_OK;
    }
    if (staged_sealed) {
        staging_next = IMG_TOTAL_BYTES;
    } else {
        staged.id = 0;
    }
    storage_loaded = 1;
    return 1;
}

static uint8_t open_storage(void)
{
    if (!spi_flash_open()) {
        return 0;
    }
    if (!storage_loaded && !load_storage()) {
        spi_flash_close();
        return 0;
    }
    return 1;
}

static uint8_t begin_staging(uint16_t id, uint32_t crc)
{
    uint8_t latest;
    uint32_t generation = active.generation;
    if (!erase_external(STAGING_IMAGE)) {
        return 0;
    }
    if (!active.id) {
        latest = history_slot(0);
        if (latest) {
            generation = history[latest].generation;
        }
    }
    staged.id = id;
    staged.crc = crc;
    staged.generation = generation + 1u;
    staged_sealed = 0;
    staging_next = 0;
    return 1;
}

static uint8_t finish_staging(void)
{
    uint8_t status;
    if (!staged_sealed) {
        status = check_payload(STAGING_IMAGE, staged.crc);
        if (status != IMG_OK) {
            if (status == IMG_CRC_ERROR) {
                image_abort();
            }
            return status;
        }
        if (!write_record(STAGING_IMAGE, &staged)) {
            /* A failed read-back can occur after the commit marker was written. */
            storage_loaded = 0;
            image_abort();
            return IMG_STORAGE_ERROR;
        }
        staged_sealed = 1;
    }
    return promote_staged() ? IMG_OK : IMG_STORAGE_ERROR;
}

void image_store_init(void)
{
    uint8_t already_refreshed;
    read_internal(ACTIVE_ADDRESS, write_buffer, META_REFRESH + sizeof(refresh_magic));
    parse_record(&active);
    already_refreshed = write_buffer[META_REFRESH] == refresh_magic[0] &&
                        write_buffer[META_REFRESH + 1u] == refresh_magic[1];
    if (active.id) {
        if (check_payload(INTERNAL_IMAGE, active.crc) == IMG_OK) {
            active_phase = already_refreshed ? IMG_PHASE_REFRESHED : IMG_PHASE_COMMITTED;
        } else {
            active.id = 0;
        }
    }
    if (open_storage()) {
        if (staged_sealed) {
            promote_staged();
        } else if (active.id) {
            trim_history();
        }
        spi_flash_close();
    }
}

uint8_t image_begin(uint16_t id, uint32_t crc)
{
    uint8_t status;
    if (!id) {
        return IMG_BAD_ARGUMENT;
    }
    if (active.id == id) {
        return active.crc == crc ? IMG_OK : IMG_WRONG_STATE;
    }
    if (image_refresh_pending()) {
        return IMG_BUSY;
    }
    if (!open_storage()) {
        return IMG_STORAGE_ERROR;
    }
    if (staged.id) {
        if (staged.id != id) {
            if (staged_sealed) {
                promote_staged();
            }
            status = IMG_BUSY;
        } else {
            status = staged.crc == crc ? IMG_OK : IMG_WRONG_STATE;
        }
    } else {
        status = begin_staging(id, crc) ? IMG_OK : IMG_STORAGE_ERROR;
    }
    spi_flash_close();
    return status;
}

uint8_t image_data(uint16_t id, uint16_t offset,
                   const __xdata uint8_t *bytes, uint8_t length)
{
    uint16_t address;
    uint8_t status;
    if (!id || !length || (offset & 1u) || (length & 1u) ||
        length > IMG_PAYLOAD_BYTES || offset > IMG_TOTAL_BYTES - length) {
        return IMG_BAD_ARGUMENT;
    }
    if (active.id == id) {
        return same_bytes((const volatile __xdata uint8_t *)(ACTIVE_ADDRESS + PAGE_BYTES + offset), bytes, length) ?
               IMG_OK : IMG_WRONG_STATE;
    }
    if (!open_storage()) {
        return IMG_STORAGE_ERROR;
    }
    address = external_address(STAGING_IMAGE, EXTERNAL_PAYLOAD + offset);
    if (staged.id != id) {
        status = IMG_WRONG_STATE;
    } else if (offset < staging_next && (staged_sealed || offset + length == staging_next)) {
        status = matches_external(address, bytes, length) ? IMG_OK : IMG_WRONG_OFFSET;
    } else if (offset != staging_next || staged_sealed) {
        status = IMG_WRONG_OFFSET;
    } else if (!program_external(address, bytes, length)) {
        image_abort();
        status = IMG_STORAGE_ERROR;
    } else {
        staging_next += length;
        status = IMG_OK;
    }
    spi_flash_close();
    return status;
}

uint8_t image_commit(uint16_t id)
{
    uint8_t status;
    if (active.id && active.id == id) {
        return IMG_OK;
    }
    if (!open_storage()) {
        return IMG_STORAGE_ERROR;
    }
    if (!staged.id || staged.id != id) {
        status = IMG_WRONG_STATE;
    } else if (staging_next != IMG_TOTAL_BYTES) {
        status = IMG_WRONG_OFFSET;
    } else {
        status = finish_staging();
    }
    spi_flash_close();
    return status;
}

uint8_t image_history_ready(void)
{
    if (storage_loaded) {
        return 1;
    }
    if (!open_storage()) {
        return 0;
    }
    spi_flash_close();
    return 1;
}

uint8_t image_history_info(uint8_t index, __xdata uint16_t *id, __xdata uint32_t *crc)
{
    uint8_t slot = storage_loaded ? history_slot(index) : 0;
    if (!slot) {
        return 0;
    }
    *id = history[slot].id;
    *crc = history[slot].crc;
    return 1;
}

uint8_t image_history_restore(uint16_t new_id, uint16_t history_id, uint32_t crc)
{
    uint8_t index;
    uint8_t slot;
    uint8_t status = IMG_WRONG_STATE;

    if (!new_id || !history_id) {
        return IMG_BAD_ARGUMENT;
    }
    if (active.id == new_id) {
        return active.crc == crc ? IMG_OK : IMG_WRONG_STATE;
    }
    if (image_refresh_pending()) {
        return IMG_BUSY;
    }
    if (!open_storage()) {
        return IMG_STORAGE_ERROR;
    }
    if (staged.id) {
        status = IMG_BUSY;
        if (staged_sealed) {
            if (staged.id == new_id && staged.crc == crc) {
                status = finish_staging();
            } else {
                promote_staged();
            }
        }
    } else {
        for (index = 0; index < IMG_HISTORY_LIMIT; ++index) {
            slot = history_slot(index);
            if (!slot) {
                break;
            }
            if (history[slot].id == history_id && history[slot].crc == crc) {
                if (begin_staging(new_id, crc) && copy_payload(slot, STAGING_IMAGE)) {
                    staging_next = IMG_TOTAL_BYTES;
                    status = finish_staging();
                } else {
                    image_abort();
                    status = IMG_STORAGE_ERROR;
                }
                break;
            }
        }
    }
    spi_flash_close();
    return status;
}

uint8_t image_status(uint16_t id, __xdata uint8_t *phase)
{
    if (staged.id && staged.id == id) {
        *phase = IMG_PHASE_RECEIVING;
        return IMG_OK;
    }
    if (active.id && active.id == id) {
        *phase = active_phase;
        return IMG_OK;
    }
    *phase = IMG_PHASE_IDLE;
    return IMG_WRONG_STATE;
}

uint8_t image_info(__xdata uint16_t *id, __xdata uint32_t *crc)
{
    if (!active.id) {
        return 0;
    }
    *id = active.id;
    *crc = active.crc;
    return 1;
}

void image_abort(void)
{
    if (!staged_sealed) {
        staged.id = 0;
    }
}

uint8_t image_receiving(void)
{
    return staged.id && !staged_sealed;
}

uint8_t image_refresh_pending(void)
{
    return active.id && active_phase == IMG_PHASE_COMMITTED;
}

uint8_t image_read(uint16_t offset, __xdata uint8_t *bytes, uint8_t length)
{
    if (!active.id || offset >= IMG_TOTAL_BYTES || length > IMG_TOTAL_BYTES - offset) {
        return 0;
    }
    read_internal(ACTIVE_ADDRESS + PAGE_BYTES + offset, bytes, length);
    return 1;
}

void image_refresh_complete(uint8_t succeeded)
{
    if (!image_refresh_pending()) {
        return;
    }
    if (succeeded) {
        write_buffer[0] = refresh_magic[0];
        write_buffer[1] = refresh_magic[1];
        write_flash(ACTIVE_ADDRESS + META_REFRESH, write_buffer, sizeof(refresh_magic));
        /* The screen has updated even if the marker needs another try at boot. */
    }
    active_phase = succeeded ? IMG_PHASE_REFRESHED : IMG_PHASE_REFRESH_FAILED;
}
