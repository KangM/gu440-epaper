#include <stdint.h>

__sfr __at (0x8F) P0INP;
__sfr __at (0xBE) SLEEP;
__sfr __at (0xC6) CLKCON;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;
__sfr __at (0xF3) P0SEL;
__sfr __at (0xF4) P1SEL;
__sfr __at (0xFD) P0DIR;
__sfr __at (0xFE) P1DIR;
__sbit __at (0x80) PANEL_POWER_N;
__sbit __at (0x84) NFC_SDA;
__sbit __at (0x86) NFC_SCL;
__sbit __at (0x90) NFC_POWER;

#ifndef NFC_P10_POWER
#define NFC_P10_POWER 0
#endif

#define SDA_MASK 0x10u
#define SCL_MASK 0x40u
#define BUS_MASK (SDA_MASK | SCL_MASK)
#define PANEL_POWER_MASK 0x01u
#define NFC_WRITE_ADDRESS 0xaau
#define NFC_READ_ADDRESS 0xabu
#define CLOCK_TIMEOUT_TICKS 813u
#define HALF_PERIOD_TICKS 2u
#define READ_GAP_TICKS 16u
#define POWER_SETTLE_TICKS 2032u
#define BLOCK_SIZE 16u
#define BLOCK_COUNT 4u
#define RECORD_SIZE 32u
#define DATA_OFFSET 8u

enum {
    I2C_OK = 0,
    I2C_NACK = 1,
    I2C_SCL_TIMEOUT = 2,
    I2C_SDA_LOW = 3,
    I2C_NOT_RUN = 0xff
};

enum {
    STAGE_IDLE = 1,
    STAGE_SELECT_ADDR = 2,
    STAGE_SELECT_BLOCK = 3,
    STAGE_SELECT_STOP = 4,
    STAGE_READ_START = 5,
    STAGE_READ_ADDR = 6,
    STAGE_READ_DATA = 7,
    STAGE_READ_STOP = 8,
    STAGE_COMPLETE = 9
};

__xdata __at (0xF100) volatile uint8_t report[16];
__xdata __at (0xF110) volatile uint8_t records[1024];

static const __code uint8_t blocks[BLOCK_COUNT] = { 0x00, 0x01, 0x02, 0xf8 };

static uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL;
    return (uint16_t)low | ((uint16_t)T1CNTH << 8);
}

static uint8_t init_clock(void)
{
    uint16_t limit = 0xffffu;
    uint8_t initial_low;

    SLEEP &= (uint8_t)~0x04;
    while (!(SLEEP & 0x40)) {
        if (--limit == 0u) {
            return 0;
        }
    }
    CLKCON &= 0x80;
    limit = 0xffffu;
    while (CLKCON & 0x7f) {
        if (--limit == 0u) {
            return 0;
        }
    }
    T1CTL = 0x0d; /* Timer 1 free-running at 26 MHz / 128. */
    initial_low = T1CNTL;
    limit = 0xfffu;
    while (T1CNTL == initial_low) {
        if (--limit == 0u) {
            return 0;
        }
    }
    return 1;
}

static void wait_ticks(uint16_t duration)
{
    uint16_t start = timer_ticks();
    uint16_t limit = 0xffffu;
    while ((uint16_t)(timer_ticks() - start) < duration && --limit != 0u) {
    }
}

static uint8_t sample_bus(void)
{
    return (uint8_t)NFC_SDA | ((uint8_t)NFC_SCL << 1);
}

static void sda_release(void)
{
    P0DIR &= (uint8_t)~SDA_MASK;
}

static void sda_low(void)
{
    P0DIR |= SDA_MASK;
}

static void scl_low(void)
{
    P0DIR |= SCL_MASK;
}

static uint8_t scl_release_wait(void)
{
    uint16_t start;
    uint16_t limit = 0x1fffu;

    P0DIR &= (uint8_t)~SCL_MASK;
    start = timer_ticks();
    while (!NFC_SCL) {
        if ((uint16_t)(timer_ticks() - start) >= CLOCK_TIMEOUT_TICKS || --limit == 0u) {
            return I2C_SCL_TIMEOUT;
        }
    }
    wait_ticks(HALF_PERIOD_TICKS);
    return I2C_OK;
}

static uint8_t i2c_start(void)
{
    uint8_t result;

    sda_release();
    result = scl_release_wait();
    if (result != I2C_OK) {
        return result;
    }
    if (!NFC_SDA) {
        return I2C_SDA_LOW;
    }
    sda_low();
    wait_ticks(HALF_PERIOD_TICKS);
    scl_low();
    return I2C_OK;
}

static uint8_t i2c_stop(void)
{
    uint8_t result;

    scl_low();
    sda_low();
    wait_ticks(HALF_PERIOD_TICKS);
    result = scl_release_wait();
    sda_release();
    wait_ticks(HALF_PERIOD_TICKS);
    if (result == I2C_OK && !NFC_SDA) {
        return I2C_SDA_LOW;
    }
    return result;
}

static uint8_t i2c_write_byte(uint8_t value)
{
    uint8_t bit_mask;
    uint8_t result;

    for (bit_mask = 0x80; bit_mask != 0; bit_mask >>= 1) {
        if (value & bit_mask) {
            sda_release();
        } else {
            sda_low();
        }
        wait_ticks(HALF_PERIOD_TICKS);
        result = scl_release_wait();
        if (result != I2C_OK) {
            return result;
        }
        scl_low();
    }

    sda_release();
    wait_ticks(HALF_PERIOD_TICKS);
    result = scl_release_wait();
    if (result != I2C_OK) {
        return result;
    }
    if (NFC_SDA) {
        result = I2C_NACK;
    }
    scl_low();
    return result;
}

static uint8_t i2c_read_byte(volatile __xdata uint8_t *output)
{
    uint8_t bit;
    uint8_t value = 0;
    uint8_t result;

    sda_release();
    for (bit = 0; bit < 8u; ++bit) {
        wait_ticks(HALF_PERIOD_TICKS);
        result = scl_release_wait();
        if (result != I2C_OK) {
            return result;
        }
        value = (value << 1) | (uint8_t)NFC_SDA;
        scl_low();
    }

    /* NT3H2111_2211 Rev. 3.6, Fig. 18: ACK all 16 bytes, then STOP. */
    sda_low();
    wait_ticks(HALF_PERIOD_TICKS);
    result = scl_release_wait();
    if (result != I2C_OK) {
        return result;
    }
    scl_low();
    *output = value;
    return I2C_OK;
}

static void read_block(volatile __xdata uint8_t *record)
{
    uint8_t result;
    uint8_t stage = STAGE_IDLE;
    uint8_t index = 0;

    record[2] = sample_bus();
    result = i2c_start();
    if (result == I2C_OK) {
        stage = STAGE_SELECT_ADDR;
        result = i2c_write_byte(NFC_WRITE_ADDRESS);
    }
    if (result == I2C_OK) {
        stage = STAGE_SELECT_BLOCK;
        result = i2c_write_byte(record[0]);
    }
    if (result == I2C_OK) {
        stage = STAGE_SELECT_STOP;
        result = i2c_stop();
    }
    if (result == I2C_OK) {
        /* 16 ticks provide a conservative >= 50 us interphase gap. */
        wait_ticks(READ_GAP_TICKS);
        stage = STAGE_READ_START;
        result = i2c_start();
    }
    if (result == I2C_OK) {
        stage = STAGE_READ_ADDR;
        result = i2c_write_byte(NFC_READ_ADDRESS);
    }
    if (result == I2C_OK) {
        stage = STAGE_READ_DATA;
        while (index < BLOCK_SIZE && result == I2C_OK) {
            result = i2c_read_byte(&record[DATA_OFFSET + index]);
            if (result == I2C_OK) {
                ++index;
            }
        }
    }

    record[5] = I2C_NOT_RUN;
    if (stage != STAGE_IDLE && stage != STAGE_SELECT_STOP && stage != STAGE_READ_START) {
        record[5] = i2c_stop();
    }
    if (result == I2C_OK) {
        stage = STAGE_READ_STOP;
        result = record[5];
    }
    if (result == I2C_OK) {
        stage = STAGE_COMPLETE;
    }

    P0DIR &= (uint8_t)~BUS_MASK;
    record[1] = result;
    record[3] = sample_bus();
    record[4] = index;
    record[6] = stage;
}

void main(void)
{
    uint16_t offset;
    uint8_t index;
    volatile __xdata uint8_t *record;

    /* The two open-drain outputs never drive high. */
    PANEL_POWER_N = 1;
    P0SEL &= (uint8_t)~(BUS_MASK | PANEL_POWER_MASK);
    P0DIR &= (uint8_t)~BUS_MASK;
    P0DIR |= PANEL_POWER_MASK;
    NFC_SDA = 0;
    NFC_SCL = 0;
    P0INP |= BUS_MASK;

    for (offset = 0; offset < sizeof(records); ++offset) {
        records[offset] = 0;
    }
    for (index = 0; index < sizeof(report); ++index) {
        report[index] = 0;
    }
    report[0] = 'N';
    report[1] = 'F';
    report[2] = 'C';
    report[3] = 1;
    report[4] = 1; /* Running. */
    report[5] = NFC_P10_POWER;
    report[6] = sample_bus();
    report[8] = BLOCK_COUNT;
    report[10] = 0x55;
    for (index = 0; index < BLOCK_COUNT; ++index) {
        record = &records[(uint16_t)index * RECORD_SIZE];
        record[0] = blocks[index];
        record[1] = I2C_NOT_RUN;
        record[5] = I2C_NOT_RUN;
    }

    if (!init_clock()) {
        report[4] = 0xe0; /* Clock failure. */
    } else {
#if NFC_P10_POWER
        /* GL120 P1_0 supplies NFC VCC and possibly SPI flash. */
        NFC_POWER = 1;
        P1SEL &= (uint8_t)~0x01u;
        P1DIR |= 0x01u;
#endif
        wait_ticks(POWER_SETTLE_TICKS);
        report[7] = sample_bus();

        for (index = 0; index < BLOCK_COUNT; ++index) {
            record = &records[(uint16_t)index * RECORD_SIZE];
            read_block(record);
            if (record[1] == I2C_OK) {
                ++report[9];
            } else {
                break;
            }
        }
        report[11] = sample_bus();
#if NFC_P10_POWER
        P1DIR &= (uint8_t)~0x01u;
#endif
        report[4] = 2; /* Snapshot complete, check per-block status. */
    }
    while (1) {
    }
}
