#include <stdint.h>
#include "ota_storage.h"

/* Standalone boot program. The application and its Flash helpers may be
   partially erased on entry. It deliberately has no C runtime startup. */
__sfr __at (0xab) BOOT_FWT;
__sfr __at (0xac) BOOT_FADDRL;
__sfr __at (0xad) BOOT_FADDRH;
__sfr __at (0xae) BOOT_FCTL;
__sfr __at (0xbe) BOOT_SLEEP;
__sfr __at (0xc6) BOOT_CLKCON;
__sfr __at (0xc7) BOOT_MEMCTR;
__sfr __at (0xc9) BOOT_WDCTL;
__sfr __at (0xd1) BOOT_DMAIRQ;
__sfr __at (0xd4) BOOT_DMA0CFGL;
__sfr __at (0xd5) BOOT_DMA0CFGH;
__sfr __at (0xd6) BOOT_DMAARM;
__sfr __at (0xe2) BOOT_T1CNTL;
__sfr __at (0xe3) BOOT_T1CNTH;
__sfr __at (0xe4) BOOT_T1CTL;
__sfr __at (0xf1) BOOT_PERCFG;
__sfr __at (0xf4) BOOT_P1SEL;
__sfr __at (0xf6) BOOT_P1INP;
__sfr __at (0xf8) BOOT_U1CSR;
__sfr __at (0xf9) BOOT_U1DBUF;
__sfr __at (0xfa) BOOT_U1BAUD;
__sfr __at (0xfc) BOOT_U1GCR;
__sfr __at (0xfe) BOOT_P1DIR;
__sbit __at (0x90) BOOT_NOR_POWER;
__sbit __at (0x94) BOOT_NOR_CS;

#define BOOT_COPY_BYTES 128u
#define CANDIDATE_HEADER ((uint16_t)OTA_CANDIDATE_BASE)
#define ROLLBACK_HEADER ((uint16_t)OTA_ROLLBACK_BASE)

/* Only boot uses these addresses, before the application clears its RAM. */
static __xdata __at (0xf100) uint8_t block[BOOT_COPY_BYTES];
static __xdata __at (0xf180) volatile uint8_t dma_descriptor[8];
static __data uint8_t record[OTA_RECORD_SIZE];
static __data uint8_t nor_bank;
static __bit io_fault;

extern void ota_boot_write(void);
extern void ota_boot_erase(void);

static uint16_t ticks(void)
{
    uint8_t low = BOOT_T1CNTL;
    return ((uint16_t)BOOT_T1CNTH << 8) | low;
}

static uint8_t exchange(uint8_t value)
{
    uint8_t remaining = 100u;
    BOOT_U1DBUF = value;
    while (!(BOOT_U1CSR & 2u)) {
        if (!--remaining) {
            io_fault = 1;
            return 0xffu;
        }
    }
    BOOT_U1CSR &= (uint8_t)~2u;
    return BOOT_U1DBUF;
}

static void addressed(uint8_t opcode, uint16_t address)
{
    BOOT_NOR_CS = 0;
    exchange(opcode);
    exchange(nor_bank);
    exchange((uint8_t)(address >> 8));
    exchange((uint8_t)address);
}

static uint8_t status(void)
{
    uint8_t value;
    BOOT_NOR_CS = 0;
    exchange(5u);
    value = exchange(0xffu);
    BOOT_NOR_CS = 1;
    return value;
}

static uint8_t mark(uint8_t offset)
{
    uint16_t start = ticks();
    nor_bank = 0;
    BOOT_NOR_CS = 0;
    exchange(6u);
    BOOT_NOR_CS = 1;
    addressed(2u, CANDIDATE_HEADER + offset);
    exchange(OTA_MARK_SET);
    BOOT_NOR_CS = 1;
    while (status() & 1u) {
        if (io_fault || (uint16_t)(ticks() - start) >= 2032u) {
            return 0;
        }
    }
    addressed(3u, CANDIDATE_HEADER + offset);
    offset = exchange(0xffu);
    BOOT_NOR_CS = 1;
    return !io_fault && offset == OTA_MARK_SET;
}

static uint8_t header(uint16_t address, uint8_t magic)
{
    uint8_t i;
    addressed(3u, address);
    for (i = 0; i != OTA_RECORD_SIZE; ++i) {
        record[i] = exchange(0xffu);
    }
    BOOT_NOR_CS = 1;
    return !io_fault && record[0] == 'O' && record[1] == 'T' &&
           record[2] == magic && record[3] == '1' &&
           (record[OTA_RECORD_ID] || record[OTA_RECORD_ID + 1u]) &&
           record[OTA_RECORD_LENGTH] == (uint8_t)OTA_APP_SIZE &&
           record[OTA_RECORD_LENGTH + 1u] == (uint8_t)(OTA_APP_SIZE >> 8) &&
           record[OTA_RECORD_READY] == OTA_MARK_SET;
}

static uint8_t verify_image(uint16_t address, uint8_t external)
{
    uint32_t crc = 0xffffffffUL;
    uint16_t i;
    uint8_t bit;
    if (external) {
        addressed(3u, address);
    }
    for (i = 0; i < OTA_APP_SIZE; ++i) {
        crc ^= external ? exchange(0xffu) : *(const __xdata uint8_t *)(address + i);
        for (bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320UL : 0UL);
        }
    }
    BOOT_NOR_CS = 1;
    crc = ~crc;
    return !io_fault && (uint8_t)crc == record[OTA_RECORD_CRC] &&
           (uint8_t)(crc >> 8) == record[OTA_RECORD_CRC + 1u] &&
           (uint8_t)(crc >> 16) == record[OTA_RECORD_CRC + 2u] &&
           (uint8_t)(crc >> 24) == record[OTA_RECORD_CRC + 3u];
}

static uint8_t flash_ready(void)
{
    uint16_t start = ticks();
    while (BOOT_FCTL & 0xc0u) {
        if ((uint16_t)(ticks() - start) >= 10156u) {
            return 0;
        }
    }
    return 1;
}

static uint8_t erase_page(uint16_t address)
{
    uint8_t cache = BOOT_MEMCTR;
    if (!flash_ready()) {
        return 0;
    }
    BOOT_FADDRH = (uint8_t)(address >> 9);
    BOOT_FADDRL = 0;
    BOOT_MEMCTR = cache | 2u;
    ota_boot_erase();
    BOOT_MEMCTR = cache;
    return flash_ready() && *(const __xdata uint8_t *)address == 0xffu;
}

static uint8_t copy_block(uint16_t source, uint16_t target, uint8_t count)
{
    uint8_t i;
    uint8_t transferred;
    const __xdata uint8_t *written = (const __xdata uint8_t *)target;
    addressed(3u, source);
    for (i = 0; i != count; ++i) {
        block[i] = exchange(0xffu);
    }
    BOOT_NOR_CS = 1;
    if (io_fault || !flash_ready()) {
        return 0;
    }
    BOOT_FADDRH = (uint8_t)(target >> 9);
    BOOT_FADDRL = (uint8_t)(target >> 1);
    dma_descriptor[5] = count;
    BOOT_DMAARM = 0x81u;
    BOOT_DMAIRQ = 0x1eu;
    BOOT_DMAARM = 1u;
    /* The descriptor needs nine system cycles before the write trigger. */
    __asm
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    __endasm;
    ota_boot_write();
    transferred = flash_ready() && (BOOT_DMAIRQ & 1u);
    BOOT_DMAARM = 0x81u;
    if (!transferred) {
        return 0;
    }
    for (i = 0; i != count; ++i) {
        if (written[i] != block[i]) {
            return 0;
        }
    }
    return 1;
}

static uint8_t install(uint16_t source)
{
    uint16_t target;
    BOOT_FWT = 0x2au;
    dma_descriptor[0] = 0xf1u;
    dma_descriptor[1] = 0;
    dma_descriptor[2] = 0xdfu;
    dma_descriptor[3] = 0xafu;
    dma_descriptor[4] = 0;
    dma_descriptor[6] = 18u;
    dma_descriptor[7] = 0x4au;
    BOOT_DMA0CFGH = 0xf1u;
    BOOT_DMA0CFGL = 0x80u;
    /* Erase the reset vector first and program its first word last, so a
       missing NOR response on a later boot cannot start a half-written app. */
    if (!erase_page(OTA_APP_BASE)) {
        return 0;
    }
    for (target = OTA_APP_BASE + BOOT_COPY_BYTES; target != OTA_APP_END; target += BOOT_COPY_BYTES) {
        if ((!(target & (OTA_APP_PAGE_SIZE - 1u)) && !erase_page(target)) ||
            !copy_block(source + (target - OTA_APP_BASE), target, BOOT_COPY_BYTES)) {
            return 0;
        }
    }
    if (!copy_block(source + 2u, OTA_APP_BASE + 2u, BOOT_COPY_BYTES - 2u) ||
        !copy_block(source, OTA_APP_BASE, 2u)) {
        return 0;
    }
    return verify_image(OTA_APP_BASE, 0);
}

static void reset(void)
{
    BOOT_WDCTL = 0x0bu;
    for (;;) {
    }
}

void ota_boot_install(void)
{
    uint16_t start;
    uint8_t id_low, id_high;
    uint8_t trial;
    uint8_t started;

    start = 0;
    BOOT_SLEEP &= (uint8_t)~4u;
    while (!(BOOT_SLEEP & 0x40u)) {
        if (!++start) {
            goto done;
        }
    }
    BOOT_CLKCON &= 0x80u;
    while (BOOT_CLKCON & 0x7fu) {
        if (!++start) {
            goto done;
        }
    }
    BOOT_T1CTL = 0x0du;
    io_fault = 0;
    nor_bank = 0;
    BOOT_P1SEL &= 0x0eu;
    BOOT_P1INP |= 0xf0u;
    BOOT_NOR_CS = 1;
    BOOT_NOR_POWER = 1;
    BOOT_P1DIR = (BOOT_P1DIR & 0x0eu) | 0x11u;
    BOOT_PERCFG |= 2u;
    BOOT_U1CSR = 0;
    BOOT_U1BAUD = 0;
    BOOT_U1GCR = 0x31u;
    BOOT_P1SEL |= 0xe0u;
    start = ticks();
    while ((uint16_t)(ticks() - start) < 8u) {
    }
    BOOT_NOR_CS = 0;
    exchange(0xabu);
    BOOT_NOR_CS = 1;
    start = ticks();
    while ((uint16_t)(ticks() - start) < 8u) {
    }

    if (!header(CANDIDATE_HEADER, 'U') || record[OTA_RECORD_CONFIRMED] == OTA_MARK_SET ||
        record[OTA_RECORD_ROLLED_BACK] == OTA_MARK_SET || record[OTA_RECORD_FAILED] == OTA_MARK_SET) {
        goto done;
    }
    trial = record[OTA_RECORD_TRIAL] != OTA_MARK_CLEAR;
    started = record[OTA_RECORD_INSTALL_STARTED] != OTA_MARK_CLEAR;
    id_low = record[OTA_RECORD_ID];
    id_high = record[OTA_RECORD_ID + 1u];
    nor_bank = 1;
    if (!header(ROLLBACK_HEADER, 'B') || id_low != record[OTA_RECORD_ID] ||
        id_high != record[OTA_RECORD_ID + 1u] || !verify_image(OTA_HEADER_SIZE, 1)) {
        if (started) {
            reset();
        }
        mark(OTA_RECORD_FAILED);
        goto done;
    }
    nor_bank = 0;
    if (!trial && header(CANDIDATE_HEADER, 'U') &&
        verify_image(CANDIDATE_HEADER + OTA_HEADER_SIZE, 1)) {
        if (!mark(OTA_RECORD_INSTALL_STARTED)) {
            if (started) {
                reset();
            }
            goto done;
        }
        if (install(CANDIDATE_HEADER + OTA_HEADER_SIZE) && mark(OTA_RECORD_TRIAL)) {
            BOOT_WDCTL = 0x08u;
            goto done;
        }
        started = 1;
    }
    if (started) {
        io_fault = 0;
        nor_bank = 1;
        if (!header(ROLLBACK_HEADER, 'B') || !install(OTA_HEADER_SIZE) ||
            !mark(OTA_RECORD_ROLLED_BACK)) {
            reset();
        }
    } else {
        mark(OTA_RECORD_FAILED);
    }
done:
    BOOT_P1SEL &= 0x0eu;
    BOOT_P1DIR &= 0x0eu;
    if (*(const __code uint8_t *)OTA_APP_BASE != 0x02u ||
        *(const __code uint8_t *)(OTA_APP_BASE + 1u) != 0x08u) {
        reset();
    }
}
