#include <stdint.h>

/* CC2510 GPIO and Timer 1 registers, TI SWRS055G. */
__sfr __at (0xBE) SLEEP;
__sfr __at (0xC6) CLKCON;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;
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

#define EPD_SIZE 213
#define EPD_WIDTH 104u
#define EPD_HEIGHT 212u
#define EPD_BYTES_PER_ROW (EPD_WIDTH / 8u)
#define EPD_PLANE_BYTES (EPD_BYTES_PER_ROW * EPD_HEIGHT)

/* The C3 H command writes the two-byte arm cookie before resetting the CC2510. */
__xdata __at (0xF0F0) volatile uint8_t armed[2];
__xdata __at (0xF100) volatile uint8_t report[16];
__xdata __at (0xF110) volatile uint8_t events[1024];

enum {
    REPORT_RUNNING = 1,
    REPORT_OK = 2,
    ERROR_CLOCK = 0xe0,
    ERROR_HARD_RESET = 0xe1,
    ERROR_SOFT_RESET = 0xe2,
    ERROR_SPI = 0xe3,
    ERROR_BOOST = 0xe4,
    ERROR_REFRESH_BUSY = 0xe5,
    ERROR_REFRESH_READY = 0xe6,
    ERROR_BOOST_OFF = 0xe7,
    ERROR_NO_PROBE = 0xe8,
};

static uint16_t elapsed_ms;
static uint16_t event_count;
static uint8_t current_stage;
static uint8_t last_pins;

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
    if (event_count >= 256u) {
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

static uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL;
    return (uint16_t)low | ((uint16_t)T1CNTH << 8);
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

static void idle_pins(void)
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

static uint8_t clock_start(void)
{
    uint16_t attempts;

    SLEEP &= (uint8_t)~0x04;
    for (attempts = 0; !(SLEEP & 0x40); ++attempts) {
        if (attempts == 0xffffu) {
            return 0;
        }
    }
    CLKCON &= 0x80;
    for (attempts = 0; CLKCON & 0x7f; ++attempts) {
        if (attempts == 0xffffu) {
            return 0;
        }
    }
    T1CTL = 0x0d; /* 26 MHz crystal, modulo-65536 free running, /128. */
    return 1;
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

static uint8_t send_frame(uint8_t index)
{
    uint16_t row;
    uint8_t column;
    uint8_t value;

    if (!command(index)) {
        return 0;
    }

    PANEL_DATA_MODE = 1;
    PANEL_CS_N = 0;
    for (row = 0; row < EPD_HEIGHT; ++row) {
        for (column = 0; column < EPD_BYTES_PER_ROW; ++column) {
            /* PDI PDLS SmallCJ: black plane 0x10, red plane 0x13, palette 10/01/00. */
            value = 0;
            if (row >= 70u && row < 140u) {
                if ((index == 0x10 && column >= 2u && column < 6u) ||
                    (index == 0x13 && column >= 7u && column < 11u)) {
                    value = 0xff;
                }
            }
            if (!spi_byte(value)) {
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

static uint8_t refresh(void)
{
    uint8_t reset_status = soft_reset();
    if (reset_status != REPORT_OK) {
        return reset_status;
    }
    stage(0x22);
    if (!command_data(0xe5, 0x19, 0, 1) ||
        !command_data(0xe0, 0x02, 0, 1) ||
        !command_data(0x00, 0xcf, 0x8d, 2)) {
        return ERROR_SPI;
    }

    stage(0x23);
    if (!send_frame(0x10) || !send_frame(0x13)) {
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
    if (!command(0x12)) {
        return ERROR_SPI;
    }
    if (!wait_busy_level(0, 1000u)) {
        return ERROR_REFRESH_BUSY;
    }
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
static uint8_t panel_report_present(void)
{
    return report[0] == 'R' && report[1] == 'F' &&
           report[2] == 1 && report[10] == EPD_WIDTH &&
           report[11] == EPD_HEIGHT && report[12] == (uint8_t)EPD_PLANE_BYTES &&
           report[13] == (uint8_t)(EPD_PLANE_BYTES >> 8);
}

static void init_report(uint8_t run_refresh, uint8_t status)
{
    uint8_t index;
    for (index = 0; index < 16u; ++index) {
        report[index] = 0;
    }
    report[0] = 'R';
    report[1] = 'F';
    report[2] = 1;
    report[3] = run_refresh;
    report[6] = status;
    report[10] = EPD_WIDTH;
    report[11] = EPD_HEIGHT;
    report[12] = (uint8_t)EPD_PLANE_BYTES;
    report[13] = (uint8_t)(EPD_PLANE_BYTES >> 8);
}

void main(void)
{
    uint8_t result;
    uint8_t run_refresh;
    uint8_t probe_ready;

    idle_pins();

    if (!panel_report_present()) {
        /* The radio bench uses the same arm cookie. Discard it on first boot. */
        armed[0] = 0;
        armed[1] = 0;
        init_report(0, 0);
        for (;;) {
        }
    }
    if (armed[0] != 0xb7 || armed[1] > 1u) {
        for (;;) {
        }
    }

    /* H requests GPIO probing. L requests refresh after a valid H capture. */
    run_refresh = armed[1] == 0;
    probe_ready = report[0] == 'R' && report[1] == 'F' &&
                  report[2] == 1 && report[3] == 0 &&
                  report[6] == REPORT_OK && report[14] == 0x21 &&
                  (report[15] & 3u) == 3u;

    /* Consume the cookie before touching the power rail. A readout reset cannot replay. */
    armed[0] = 0;
    armed[1] = 0;
    init_report(run_refresh, REPORT_RUNNING);

    if (run_refresh && !probe_ready) {
        report[6] = ERROR_NO_PROBE;
        for (;;) {
        }
    }

    if (!clock_start()) {
        report[6] = ERROR_CLOCK;
        for (;;) {
        }
    }

    power_reset();
    if (run_refresh) {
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
    } else {
        stage(0x15);
        wait_ms(500);
        /* Validate BUSY, then send only the logic-level soft-reset command. */
        result = soft_reset();
        report[14] = current_stage;
    }
    power_cut();
    report[6] = result;

    for (;;) {
    }
}
