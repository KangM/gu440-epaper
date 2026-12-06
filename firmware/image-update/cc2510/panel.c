#include "hardware.h"
#include "image_store.h"
#include "panel.h"

/* CC2510 GPIO and Timer 1 registers, TI SWRS055G. */
__sfr __at (0xF1) PERCFG;
__sfr __at (0xF3) P0SEL;
__sfr __at (0xF4) P1SEL;
__sfr __at (0xF5) P2SEL;
__sfr __at (0xF6) P1INP;
__sfr __at (0xF7) P2INP;
__sfr __at (0xFD) P0DIR;
__sfr __at (0xFE) P1DIR;
__sfr __at (0xFF) P2DIR;

__sbit __at (0x80) PANEL_POWER_N;
__sbit __at (0x81) PANEL_CS_N;
__sbit __at (0x83) PANEL_MOSI;
__sbit __at (0x85) PANEL_SCLK;
__sbit __at (0x92) PANEL_DATA_MODE;
__sbit __at (0x93) PANEL_BUSY;
__sbit __at (0xA0) PANEL_RESET_N;

__sfr __at (0x86) U0CSR;
__sfr __at (0xC1) U0DBUF;
__sfr __at (0xC2) U0BAUD;
__sfr __at (0xC5) U0GCR;


/* The C3 diagnostic firmware can still read the refresh trace at F100. */
__xdata __at (0xF100) volatile uint8_t report[16];
__xdata __at (0xF110) volatile uint8_t events[752];

enum {
    REPORT_RUNNING = 1,
    REPORT_OK = 2,
    ERROR_HARD_RESET = 0xe1,
    ERROR_SOFT_RESET = 0xe2,
    ERROR_SPI = 0xe3,
    ERROR_BOOST = 0xe4,
    ERROR_REFRESH_BUSY = 0xe5,
    ERROR_REFRESH_READY = 0xe6,
    ERROR_BOOST_OFF = 0xe7,
};

static __xdata uint8_t row_bytes[13];
static uint16_t elapsed_ms;
static uint16_t event_count;
static uint8_t current_stage;
static uint8_t last_pins;

/* Panel setting register, the two bytes the COG expects after command 0x00.
   The factory pair for this BWR panel is 0xcf 0x8d, which is what the shop
   firmware writes and what we keep for normal use. Bit 5 picks where the
   waveform comes from: clear reads the OTP, set reads the five LUT registers at
   0x20..0x24. Bit 4 drops the red plane.

   Experiments done so far: raising bit 5 alone (0xef) with the LUT registers
   still at their zero reset value drove the red plane into faint lines, so the
   register path is open; raising bit 4 alone (0xdf) gave the black/white
   waveform, which finishes far sooner than the tri-colour one but is still
   global. Register LUTs are the only way to a waveform that stops part way. */

#ifndef PANEL_PSR1
#define PANEL_PSR1 0xcf
#endif
#ifndef PANEL_PSR2
#define PANEL_PSR2 0x8d
#endif

/* Display update control 2 (command 0x22). 0xc7 runs the normal full waveform,
   0xcc asks for display mode 2, where the controller compares the frame in RAM
   with the one already on screen and drives only the pixels that differ. */
#ifndef PANEL_UPDATE
#define PANEL_UPDATE 0xc7
#endif

/* Set by the image dispatcher from the BEGIN frame. Zero means a normal full
   refresh; anything else stops the waveform early to leave a grey. */
/* The OTA build has no spare ROM under SDCC 4.0.0, so the half refresh is
   compiled out there. The build that ships to the tag over NFC keeps it. */
#ifndef IMAGE_ENABLE_OTA
__xdata uint8_t panel_hold;
#endif

static uint8_t pins(void)
{
    return (uint8_t)PANEL_BUSY |
           ((uint8_t)PANEL_RESET_N << 1) |
           ((uint8_t)PANEL_POWER_N << 2);
}

static void record(uint8_t level)
{
    uint16_t position;

    if ((level & 0x07u) == 0u) {
        report[15] |= 1u; /* BUSY low with logic supply on and RES# low. */
    }
    if ((level & 0x07u) == 3u) {
        report[15] |= 2u; /* BUSY high with logic supply on and RES# high. */
    }
    if (event_count >= sizeof(events) / 4u) {
        report[8] = 1;
        return;
    }

    position = event_count * 4u;
    events[position] = (uint8_t)elapsed_ms;
    events[position + 1] = (uint8_t)(elapsed_ms >> 8);
    events[position + 2] = current_stage;
    events[position + 3] = level;
    ++event_count;
    report[4] = (uint8_t)event_count;
    report[5] = (uint8_t)(event_count >> 8);
}

static void stage(uint8_t stage_id)
{
    current_stage = stage_id;
    report[7] = stage_id;
    last_pins = pins();
    record(last_pins);
}

static void millisecond(void)
{
    uint16_t start = timer_ticks();

    while ((uint16_t)(timer_ticks() - start) < 203u) {
    }
    ++elapsed_ms;

    {
        uint8_t level = pins();
        if (level != last_pins) {
            last_pins = level;
            record(level);
        }
    }
}

static void wait_ms(uint16_t delay)
{
    while (delay--) {
        millisecond();
    }
}

void panel_init(void)
{
    PANEL_POWER_N = 1;
    PANEL_CS_N = 0;
    PANEL_MOSI = 0;
    PANEL_SCLK = 0;
    PANEL_DATA_MODE = 0;
    PANEL_RESET_N = 0;

    P0SEL &= (uint8_t)~0x2b;
    P1SEL &= (uint8_t)~0x0c;
    P2SEL &= (uint8_t)~0x01;
    P0DIR |= 0x2b;
    P1DIR = (P1DIR & (uint8_t)~0x08) | 0x04;
    P1INP |= 0x08;
    P2DIR |= 0x01;
}

static void power_reset(void)
{
    stage(0x10); /* Logic supply off, RES# asserted. */
    wait_ms(20);
    PANEL_POWER_N = 0;
    stage(0x11); /* Logic supply on, RES# stays asserted for 5 ms. */
    wait_ms(5);
    PANEL_RESET_N = 1;
    stage(0x12);
    wait_ms(5);
    PANEL_RESET_N = 0;
    stage(0x13);
    wait_ms(10);
    PANEL_RESET_N = 1;
    stage(0x14);
    wait_ms(5);
}

static void power_cut(void)
{
    /* Leave BUSY tristated even during power-off. Do not drive its line. */
    P2INP |= 0x01;
    P2DIR &= (uint8_t)~0x01;
    PANEL_CS_N = 0;
    PANEL_DATA_MODE = 0;
    P0SEL &= (uint8_t)~0x28;
    PANEL_MOSI = 0;
    PANEL_SCLK = 0;
    PANEL_POWER_N = 1;
    stage(0x30);
    wait_ms(150);
    PANEL_RESET_N = 0;
    P2DIR |= 0x01;
    stage(0x31);
    wait_ms(20);
}

static uint8_t wait_busy_level(uint8_t high, uint16_t timeout_ms)
{
    while ((uint8_t)PANEL_BUSY != high) {
        if (timeout_ms == 0) {
            return 0;
        }
        --timeout_ms;
        millisecond();
    }

    return 1;
}

static void spi_init(void)
{
    PERCFG &= (uint8_t)~0x01;
    U0CSR = 0;
    U0GCR = 0x20 | 15; /* SPI mode 0, MSB first, 812.5 kHz at 26 MHz. */
    U0BAUD = 0;
    PANEL_CS_N = 1;
    P0SEL |= 0x28; /* USART0 MOSI and SCLK; CS remains a GPIO. */
}

static uint8_t spi_byte(uint8_t value)
{
    uint16_t start = timer_ticks();
    U0CSR &= (uint8_t)~0x02;
    U0DBUF = value;
    while (!(U0CSR & 0x02)) {
        if ((uint16_t)(timer_ticks() - start) >= 40u) {
            return 0;
        }
    }
    return 1;
}

static uint8_t command(uint8_t index)
{
    uint8_t status;
    report[9] = index;
    PANEL_DATA_MODE = 0;
    PANEL_CS_N = 0;
    status = spi_byte(index);
    PANEL_CS_N = 1;
    return status;
}

static uint8_t command_data(uint8_t index, uint8_t first, uint8_t second, uint8_t length)
{
    uint8_t status;

    if (!command(index)) {
        return 0;
    }

    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    status = spi_byte(first);
    if (status && length == 2u) {
        status = spi_byte(second);
    }
    PANEL_CS_N = 1;
    return status;
}

static uint8_t send_frame(uint8_t index, uint16_t offset)
{
    uint16_t row;
    uint8_t column;

    if (!command(index)) {
        return 0;
    }

    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    for (row = 0; row < IMG_HEIGHT; ++row, offset += sizeof(row_bytes)) {
        if (!image_read(offset, row_bytes, sizeof(row_bytes))) {
            PANEL_CS_N = 1;
            return 0;
        }
        for (column = 0; column < sizeof(row_bytes); ++column) {
            if (!spi_byte(row_bytes[column])) {
                PANEL_CS_N = 1;
                return 0;
            }
        }
    }
    PANEL_CS_N = 1;
    return 1;
}

static uint8_t soft_reset(void)
{
    stage(0x20);
    if (!wait_busy_level(1, 300u) || (report[15] & 3u) != 3u) {
        return ERROR_HARD_RESET;
    }

    spi_init();
    if (!command_data(0x00, 0x0e, 0, 1)) {
        return ERROR_SPI;
    }
    stage(0x21);
    wait_ms(5);
    if (!wait_busy_level(1, 1000u)) {
        return ERROR_SOFT_RESET;
    }
    return REPORT_OK;
}

#ifdef PANEL_SELFTEST
static void init_report(void);

/* Standalone register-LUT experiment. The firmware draws its own pattern, so it
   needs neither the image store nor the phone, and it leaves an eight band ramp
   on the glass.

   The waveform is ours, not the OTP's. Five LUT tables of six bytes per group:
   level, four phase lengths, repeat count. Level 0x00 is ground, so a table with
   level 0x00 never moves anything. The two tables that move charge are the ones
   for the transitions into ink: 0x80 on one, 0x40 on the other. Which of the two
   is "white to black" differs between the tri-colour and the monochrome map, so
   both carry the same phase length and it does not matter.

   A phase is counted in frames of about 10 ms, so a table with Tx = 0x20 holds
   the pixel for roughly 320 ms, which is what GxEPD2 uses as a whole partial
   refresh. Anything shorter pushes the particle part of the way and stops, and
   that is the grey.

   The run: rows 0..3 are inked by the ordinary OTP full refresh and never
   touched again, so they are a true black reference. Then eight passes; pass k
   inks bands 0..k, each pass with a longer phase than the last. A band stops
   being written as white the moment it is inked, so no pass ever asks for a
   black-to-white transition and nothing already laid down is erased. Whether the
   charge piles up per pass or only the last drive counts, the ramp stays
   monotone, and the bottom eight rows stay white as the other reference. */
#define SELFTEST_BANDS 8u
#define SELFTEST_BAND_ROWS 25u
#define SELFTEST_TOP_ROWS 4u
#define SELFTEST_TX_MIN 0x04u
#define SELFTEST_TX_STEP 0x04u
#define SELFTEST_PSR_OTP 0xcfu
#define SELFTEST_PSR_REG 0xffu

static uint8_t fill_frame(uint8_t index, uint8_t value)
{
    uint8_t row;
    uint8_t column;

    if (!command(index)) {
        return 0;
    }
    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    for (row = 0; row < IMG_HEIGHT; ++row) {
        for (column = 0; column < sizeof(row_bytes); ++column) {
            if (!spi_byte(value)) {
                PANEL_CS_N = 1;
                return 0;
            }
        }
    }
    PANEL_CS_N = 1;
    return 1;
}

/* Ink rows 0..3 and bands 0..last_band into the black frame. Rows past the ramp
   stay white, which is the reference the eye needs to judge the ramp by. */
static uint8_t fill_pattern(uint8_t last_band)
{
    uint8_t row;
    uint8_t column;
    uint8_t ink;
    uint8_t band;

    if (!command(0x10)) {
        return 0;
    }
    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    for (row = 0; row < IMG_HEIGHT; ++row) {
        if (row < SELFTEST_TOP_ROWS) {
            ink = 0xffu;
        } else if (row >= SELFTEST_TOP_ROWS + SELFTEST_BANDS * SELFTEST_BAND_ROWS) {
            ink = 0x00u;
        } else {
            band = (uint8_t)((row - SELFTEST_TOP_ROWS) / SELFTEST_BAND_ROWS);
            ink = (band <= last_band) ? 0xffu : 0x00u;
        }
        for (column = 0; column < sizeof(row_bytes); ++column) {
            if (!spi_byte(ink)) {
                PANEL_CS_N = 1;
                return 0;
            }
        }
    }
    PANEL_CS_N = 1;
    return 1;
}

/* One LUT table: group zero is ours, every other group stays zero. Command 0x20
   takes 44 bytes because it holds one more group than the other four. */
static uint8_t send_lut(uint8_t index, uint8_t level, uint8_t tx, uint8_t total)
{
    uint8_t sent;

    if (!command(index)) {
        return 0;
    }
    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    if (!spi_byte(level) || !spi_byte(tx) || !spi_byte(0x01u) ||
        !spi_byte(0x00u) || !spi_byte(0x00u) || !spi_byte(0x01u)) {
        PANEL_CS_N = 1;
        return 0;
    }
    for (sent = 6u; sent < total; ++sent) {
        if (!spi_byte(0x00u)) {
            PANEL_CS_N = 1;
            return 0;
        }
    }
    PANEL_CS_N = 1;
    return 1;
}

static uint8_t send_luts(uint8_t tx)
{
    return send_lut(0x20, 0x00, tx, 44) &&
           send_lut(0x21, 0x00, tx, 42) &&
           send_lut(0x22, 0x80, tx, 42) &&
           send_lut(0x23, 0x40, tx, 42) &&
           send_lut(0x24, 0x00, tx, 42);
}

static uint8_t selftest_update(uint8_t mode)
{
    if (!command_data(0x22, mode, 0, 1) || !command(0x12)) {
        return ERROR_SPI;
    }
    if (!wait_busy_level(0, 2000u)) {
        return ERROR_REFRESH_BUSY;
    }
    if (!wait_busy_level(1, 60000u)) {
        return ERROR_REFRESH_READY;
    }
    return REPORT_OK;
}

uint8_t panel_selftest(void)
{
    uint8_t pass;
    uint8_t tx;
    uint8_t status;

    elapsed_ms = 0;
    event_count = 0;
    init_report();
    power_reset();
    status = soft_reset();
    if (status != REPORT_OK) {
        power_cut();
        report[6] = status;
        return 0;
    }

    stage(0x22);
    if (!command_data(0xe5, 0x19, 0, 1) || !command_data(0xe0, 0x02, 0, 1) ||
        !command_data(0x00, SELFTEST_PSR_OTP, PANEL_PSR2, 2)) {
        status = ERROR_SPI;
        goto finish;
    }

    stage(0x23);
    if (!command(0x04)) {
        status = ERROR_SPI;
        goto finish;
    }
    wait_ms(5);
    if (!wait_busy_level(1, 2000u)) {
        status = ERROR_BOOST;
        goto finish;
    }

    /* First pass uses the ordinary OTP waveform and inks nothing but the four
       reference rows, so the glass starts clean and true black is on record. */
    stage(0x24);
    if (!fill_pattern(SELFTEST_BANDS) || !fill_frame(0x13, 0x00)) {
        status = ERROR_SPI;
        goto finish;
    }
    status = selftest_update(0xc7);
    if (status != REPORT_OK) {
        goto finish;
    }

    stage(0x25);
    if (!command_data(0x00, SELFTEST_PSR_REG, PANEL_PSR2, 2)) {
        status = ERROR_SPI;
        goto finish;
    }

    for (pass = 0; pass < SELFTEST_BANDS; ++pass) {
        tx = (uint8_t)(SELFTEST_TX_MIN + pass * SELFTEST_TX_STEP);
        stage((uint8_t)(0x40u + pass));
        if (!send_luts(tx) || !fill_pattern(pass) || !fill_frame(0x13, 0x00)) {
            status = ERROR_SPI;
            goto finish;
        }
        status = selftest_update(0xcc);
        if (status != REPORT_OK) {
            goto finish;
        }
    }
    status = REPORT_OK;

finish:
    report[14] = current_stage;
    power_cut();
    report[6] = status;
    return status == REPORT_OK;
}
#endif

static uint8_t refresh(void)
{
    uint8_t reset_status = soft_reset();
    if (reset_status != REPORT_OK) {
        return reset_status;
    }
    stage(0x22);
    if (!command_data(0xe5, 0x19, 0, 1) ||
        !command_data(0xe0, 0x02, 0, 1) ||
        !command_data(0x00, PANEL_PSR1, PANEL_PSR2, 2)) {
        return ERROR_SPI;
    }

    stage(0x23);
    if (!send_frame(0x10, 0) || !send_frame(0x13, IMG_PLANE_BYTES)) {
        return ERROR_SPI;
    }

    stage(0x24);
    if (!command(0x04)) {
        return ERROR_SPI;
    }
    wait_ms(5);
    if (!wait_busy_level(1, 2000u)) {
        return ERROR_BOOST;
    }

    stage(0x25);
    if (!command_data(0x22, PANEL_UPDATE, 0, 1) || !command(0x12)) {
        return ERROR_SPI;
    }
    if (!wait_busy_level(0, 1000u)) {
        return ERROR_REFRESH_BUSY;
    }
#ifndef IMAGE_ENABLE_OTA
    if (panel_hold) {
        /* Busy low means the waveform has started. Waiting here instead of
           for BUSY high lets power_cut() pull the supply while the pixels are
           still moving, so black lands as a dark grey. */
        uint8_t steps = panel_hold;
        stage(0x28);
        while (steps--) {
            wait_ms(100u);
        }
        report[15] |= 4u;
        return REPORT_OK;
    }
#endif
    stage(0x26);
    if (!wait_busy_level(1, 45000u)) {
        return ERROR_REFRESH_READY;
    }

    stage(0x27);
    if (!command(0x02)) {
        return ERROR_SPI;
    }
    wait_ms(5);
    if (!wait_busy_level(1, 2000u)) {
        return ERROR_BOOST_OFF;
    }

    return REPORT_OK;
}
static void init_report(void)
{
    uint8_t index;
    for (index = 0; index < 16u; ++index) {
        report[index] = 0;
    }
    report[0] = 'R';
    report[1] = 'F';
    report[2] = 1;
    report[3] = 1;
    report[6] = REPORT_RUNNING;
    report[10] = IMG_WIDTH;
    report[11] = IMG_HEIGHT;
    report[12] = (uint8_t)IMG_PLANE_BYTES;
    report[13] = (uint8_t)(IMG_PLANE_BYTES >> 8);
}

uint8_t panel_refresh_image(void)
{
    uint8_t result;

    elapsed_ms = 0;
    event_count = 0;
    init_report();
    power_reset();
    result = refresh();
    report[14] = current_stage;
    if (result != REPORT_OK && current_stage >= 0x24 && PANEL_BUSY) {
        uint8_t prior_command = report[9];
        if (command(0x02)) {
            wait_ms(5);
            wait_busy_level(1, 2000u);
        }
        report[9] = prior_command;
    }
    power_cut();
    report[6] = result;
    return result == REPORT_OK;
}
