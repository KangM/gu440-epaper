#include "hardware.h"
#include "spi_flash.h"

/* CC2510 USART1 Alt. 2, TI SWRS055G §§12.4 and 12.14. */
__sfr __at (0xf1) FLASH_PERCFG;
__sfr __at (0xf4) FLASH_P1SEL;
__sfr __at (0xf6) FLASH_P1INP;
__sfr __at (0xf8) FLASH_U1CSR;
__sfr __at (0xf9) FLASH_U1DBUF;
__sfr __at (0xfa) FLASH_U1BAUD;
__sfr __at (0xfc) FLASH_U1GCR;
__sfr __at (0xfe) FLASH_P1DIR;
__sbit __at (0x90) FLASH_POWER;
__sbit __at (0x94) FLASH_CS;

#define POWER_MASK 0x01u
#define CS_MASK 0x10u
#define PORT_MASK 0xf0u
#define USART_PINS 0xe0u
#define CAPACITY 0x20000UL
#define STATUS_BUSY 0x01u
#define STATUS_WRITE_ENABLED 0x02u
#define STATUS_BLOCK_PROTECTED 0x0cu

static uint8_t old_power_direction;
static uint8_t old_power_level;
static uint8_t selected;
static uint8_t transfer_fault;

static uint8_t exchange(uint8_t value)
{
    uint8_t attempts = 64u;

    FLASH_U1DBUF = value;
    while (!(FLASH_U1CSR & 0x02u)) {
        if (!--attempts) {
            transfer_fault = 1;
            return 0xffu;
        }
    }
    FLASH_U1CSR &= (uint8_t)~0x02u;
    return FLASH_U1DBUF;
}

static void command(uint8_t code)
{
    FLASH_CS = 0;
    exchange(code);
    FLASH_CS = 1;
}

static uint8_t flash_status(void)
{
    uint8_t status;
    FLASH_CS = 0;
    exchange(0x05u);
    status = exchange(0xffu);
    FLASH_CS = 1;
    return status;
}

uint8_t spi_flash_open(void)
{
    uint8_t manufacturer;
    uint8_t family;
    uint8_t size;

    old_power_direction = FLASH_P1DIR & POWER_MASK;
    old_power_level = FLASH_POWER;
    transfer_fault = 0;
    FLASH_P1SEL &= (uint8_t)~(PORT_MASK | POWER_MASK);
    FLASH_P1INP |= PORT_MASK;
    FLASH_CS = 1;
    FLASH_POWER = 1;
    FLASH_P1DIR = (FLASH_P1DIR & (uint8_t)~PORT_MASK) | CS_MASK | POWER_MASK;
    FLASH_PERCFG |= 0x02u;
    FLASH_U1CSR = 0; /* SPI master. */
    FLASH_U1BAUD = 0;
    FLASH_U1GCR = 0x31u; /* Mode 0, MSB first, fSYS / 8. */
    FLASH_P1SEL |= USART_PINS;

    /* W25X10CL §9.1 gives tVSL of 10 us. */
    delay_ticks(5u);
    command(0xabu); /* Return from deep power-down if the rail stayed on. */
    delay_ticks(2u);
    FLASH_CS = 0;
    exchange(0x9fu);
    manufacturer = exchange(0xffu);
    family = exchange(0xffu);
    size = exchange(0xffu);
    FLASH_CS = 1;
    selected = !transfer_fault && manufacturer == 0xefu && family == 0x30u && size == 0x11u;
    if (!selected) {
        spi_flash_close();
    }
    return selected;
}

void spi_flash_close(void)
{
    if (selected && !transfer_fault && !(flash_status() & STATUS_BUSY)) {
        command(0xb9u);
        delay_ticks(2u); /* Enter deep power-down before releasing /CS. */
    }
    selected = 0;
    FLASH_P1DIR &= (uint8_t)~PORT_MASK;
    FLASH_P1SEL &= (uint8_t)~PORT_MASK;
    if (old_power_direction) {
        FLASH_POWER = old_power_level;
    } else {
        FLASH_P1DIR &= (uint8_t)~POWER_MASK;
    }
}

static uint8_t wait_ready(uint16_t timeout)
{
    uint32_t start = uptime_ms();
    uint8_t status;
    do {
        status = flash_status();
        if (transfer_fault) {
            return 0;
        }
        if (!(status & STATUS_BUSY)) {
            return !(status & STATUS_WRITE_ENABLED);
        }
        delay_ticks(20u);
    } while (uptime_ms() - start < timeout);
    return 0;
}

static uint8_t write_enable(void)
{
    uint8_t status;
    command(0x06u);
    status = flash_status();
    if (!transfer_fault && !(status & (STATUS_BUSY | STATUS_BLOCK_PROTECTED)) &&
        !(status & STATUS_WRITE_ENABLED)) {
        /* A newly powered chip may still be within its 5 ms write inhibit. */
        delay_ticks(1219u);
        command(0x06u);
        status = flash_status();
    }
    return !transfer_fault && (status & (STATUS_BUSY | STATUS_WRITE_ENABLED | STATUS_BLOCK_PROTECTED)) ==
                              STATUS_WRITE_ENABLED;
}

static void start_addressed(uint8_t code, uint32_t address)
{
    FLASH_CS = 0;
    exchange(code);
    exchange((uint8_t)(address >> 16));
    exchange((uint8_t)(address >> 8));
    exchange((uint8_t)address);
}

uint8_t spi_flash_read(uint32_t address, __xdata uint8_t *bytes, uint8_t length)
{
    if (!selected || !length || address > CAPACITY - length) {
        return 0;
    }
    start_addressed(0x03u, address);
    while (length--) {
        *bytes++ = exchange(0xffu);
    }
    FLASH_CS = 1;
    return !transfer_fault;
}

uint8_t spi_flash_program(uint32_t address, const __xdata uint8_t *bytes, uint8_t length)
{
    if (!selected || !length || address > CAPACITY - length) {
        return 0;
    }
    while (length) {
        uint16_t remaining_in_page = 256u - (uint8_t)address;
        uint8_t chunk = length > remaining_in_page ? (uint8_t)remaining_in_page : length;
        uint8_t i;
        if (!write_enable()) {
            return 0;
        }
        start_addressed(0x02u, address);
        for (i = 0; i < chunk; ++i) {
            exchange(*bytes++);
        }
        FLASH_CS = 1;
        if (!wait_ready(5u)) {
            return 0;
        }
        length -= chunk;
        address += chunk;
    }
    return 1;
}

uint8_t spi_flash_erase_sector(uint32_t address)
{
    if (!selected || address >= CAPACITY || (address & (SPI_FLASH_SECTOR_BYTES - 1u)) ||
        !write_enable()) {
        return 0;
    }
    start_addressed(0x20u, address);
    FLASH_CS = 1;
    return wait_ready(320u);
}
