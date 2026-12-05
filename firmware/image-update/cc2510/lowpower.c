#include "hardware.h"
#include "lowpower.h"

/* TI SWRS055G §§12.1/12.8 and SWRZ014D issues 1 and 3. */
__sfr __at (0x87) LP_PCON;
__sfr __at (0x8a) LP_P1IFG;
__sfr __at (0x8c) LP_PICTL;
__sfr __at (0x8d) LP_P1IEN;
__sfr __at (0x9a) LP_IEN2;
__sfr __at (0xa1) LP_WORIRQ;
__sfr __at (0xa2) LP_WORCTRL;
__sfr __at (0xa3) LP_WOREVT0;
__sfr __at (0xa4) LP_WOREVT1;
__sfr __at (0xa5) LP_WORTIME0;
__sfr __at (0xa8) LP_IEN0;
__sfr __at (0xb8) LP_IEN1;
__sfr __at (0xbe) LP_SLEEP;
__sfr __at (0xc6) LP_CLKCON;
__sfr __at (0xc7) LP_MEMCTR;
__sfr __at (0xd1) LP_DMAIRQ;
__sfr __at (0xd4) LP_DMA0CFGL;
__sfr __at (0xd5) LP_DMA0CFGH;
__sfr __at (0xd6) LP_DMAARM;
__sfr __at (0xe4) LP_T1CTL;
__sfr __at (0xf4) LP_P1SEL;
__sfr __at (0xf5) LP_P2SEL;
__sfr __at (0xfe) LP_P1DIR;
__sfr __at (0xff) LP_P2DIR;
__sbit __at (0x91) LP_FD;
__sbit __at (0xa1) LP_WHITE_LED;
__sbit __at (0xa2) LP_LED_BOOST;
__sbit __at (0xc7) LP_STIF;
__sbit __at (0xeb) LP_P1IF;

#define HF_RC_CLOCK 0xc9u /* Both 13 MHz dividers, OSC=1, OSC32K=1. */
#define HF_RC_READY 0x20u
#define EVENT0_MASK 0x10u
#define TIMER_IRQ 0x20u
#define GLOBAL_IRQ 0x80u
#define FD_MASK 0x02u
#define LED_MASK 0x06u
#define PORT1_IRQ 0x10u
#define CLOCK_PD 0x04u
#define CACHE_DISABLE 0x02u
#define WAKE_TIMER 0x01u
#define WAKE_PORT1 0x02u
/* The calibrated RC clock is 104/3 ticks per ms. Resolution 1 counts
   every 32 ticks, so longer intervals still fit the 16-bit compare. */
#define SLEEP_FINE_COMPARE ((IMAGE_SLEEP_MS * 104UL + 1UL) / 3UL)
#if SLEEP_FINE_COMPARE <= 65535UL
#define SLEEP_TIMER_RESOLUTION 0u
#define SLEEP_COMPARE SLEEP_FINE_COMPARE
#else
#define SLEEP_TIMER_RESOLUTION 1u
#define SLEEP_COMPARE ((IMAGE_SLEEP_MS * 104UL + 48UL) / 96UL)
#endif
#if SLEEP_COMPARE == 0 || SLEEP_COMPARE > 65535UL
#error Sleep interval must fit the 16-bit Event 0 compare register
#endif

/* XDATA through FDA1 survives PM2. F500 follows the optional RF capture
   buffer and sits in the final row of the C3 T diagnostic dump. */
struct power_report {
    uint8_t signature[4];
    uint16_t boots;
    uint16_t entries;
    uint16_t timer_wakes;
    uint16_t port1_wakes;
    uint8_t errors;
    uint8_t last_wake;
    uint8_t fd_without_field;
    uint8_t fd_with_field;
};

__xdata __at (0xf500) static volatile struct power_report power_report;
static __xdata uint8_t sleep_buffer[7];
static __xdata uint8_t sleep_dma[8];
static volatile uint8_t wake_reason;
static uint8_t available;

void lowpower_timer_isr(void) __interrupt (5)
{
    LP_SLEEP &= (uint8_t)~0x03u;
    LP_WORIRQ = EVENT0_MASK; /* Clear module flag before the CPU flag. */
    LP_STIF = 0;
    wake_reason |= WAKE_TIMER;
}

#ifdef IMAGE_FD_WAKE
void lowpower_fd_isr(void) __interrupt (15)
{
    LP_SLEEP &= (uint8_t)~0x03u;
    LP_P1IFG = (uint8_t)~FD_MASK;
    LP_P1IF = 0;
    wake_reason |= WAKE_PORT1;
}
#endif

void lowpower_init(void)
{
    uint16_t addr;
    uint8_t i;

    /* Read the candidate pin without driving a possible NFC FD output. */
    LP_P1DIR &= (uint8_t)~FD_MASK;
    LP_P1SEL &= (uint8_t)~FD_MASK;
    /* P2.0 is the separate panel reset pin. */
    LP_WHITE_LED = 0;
    LP_LED_BOOST = 0;
    LP_P2SEL &= (uint8_t)~LED_MASK;
    LP_P2DIR |= LED_MASK;
#ifdef IMAGE_FD_WAKE
    LP_PICTL |= 0x02u; /* Port 1 falling edge, with only P1.1 enabled. */
    LP_P1IEN = FD_MASK;
#endif
    if (power_report.signature[0] != 'P' || power_report.signature[1] != 'M' ||
        power_report.signature[2] != '2' || power_report.signature[3] != 1) {
        power_report.signature[0] = 'P';
        power_report.signature[1] = 'M';
        power_report.signature[2] = '2';
        power_report.signature[3] = 1;
        power_report.boots = 0;
        power_report.entries = 0;
        power_report.timer_wakes = 0;
        power_report.port1_wakes = 0;
        power_report.errors = 0;
        power_report.last_wake = 0;
        power_report.fd_without_field = 0;
        power_report.fd_with_field = 0;
    }
    ++power_report.boots;

    for (i = 0; i < sizeof(sleep_buffer) - 1u; ++i) {
        sleep_buffer[i] = 0x06u; /* Oscillator not selected off; PM2. */
    }
    sleep_buffer[i] = CLOCK_PD;   /* Final DMA byte clears SLEEP.MODE. */
    addr = (uint16_t)sleep_buffer;
    sleep_dma[0] = (uint8_t)(addr >> 8);
    sleep_dma[1] = (uint8_t)addr;
    sleep_dma[2] = 0xdfu;
    sleep_dma[3] = 0xbeu; /* SLEEP's XDATA alias. */
    sleep_dma[4] = 0;
    sleep_dma[5] = sizeof(sleep_buffer);
    sleep_dma[6] = 0x20u; /* Fixed length block, manual trigger. */
    sleep_dma[7] = 0x42u; /* Increment source, fixed destination, high priority. */
    available = 1;
}

uint8_t lowpower_available(void)
{
    return available;
}

void lowpower_observe_fd(uint8_t field)
{
    uint8_t sample = LP_FD ? 2u : 1u;
    if (field == 1u) {
        power_report.fd_without_field |= sample;
    } else if (field == 2u) {
        power_report.fd_with_field |= sample;
    }
}

static uint8_t wait_low_speed_edge(void)
{
    uint8_t old = LP_WORTIME0;
    uint16_t attempts = 0;
    while (LP_WORTIME0 == old) {
        if (!++attempts) {
            return 0;
        }
    }
    return 1;
}

/* Do not insert code between SLEEP.MODE, DMAREQ, and PCON.IDLE.
   The assembler gives the timing sequence specified in SWRZ014D figure 1. */
static void enter_pm2(void) __naked
{
    __asm
        mov _LP_SLEEP,#0x06
        nop
        nop
        nop
        mov a,_LP_SLEEP
        anl a,#0x03
        jz 00001$
        mov 0xd7,#0x01
        nop
        orl _LP_PCON,#0x01
        nop
00001$:
        ret
    __endasm;
}

uint8_t lowpower_sleep(void)
{
    uint16_t addr;
    uint16_t attempts = 0;
    uint8_t saved_desc_high = LP_DMA0CFGH;
    uint8_t saved_desc_low = LP_DMA0CFGL;
    uint8_t saved_cache = LP_MEMCTR;

    wake_reason = 0;
    LP_IEN0 = 0;
    LP_IEN1 = 0;
    LP_IEN2 = 0;
    LP_SLEEP &= (uint8_t)~CLOCK_PD;
    LP_CLKCON = HF_RC_CLOCK;
    while (LP_CLKCON != HF_RC_CLOCK || !(LP_SLEEP & HF_RC_READY)) {
        if (!++attempts) {
            goto clock_or_timer_error;
        }
    }
    LP_WORCTRL = 0x04u | SLEEP_TIMER_RESOLUTION; /* Reset Sleep Timer. */
    if (!wait_low_speed_edge() || !wait_low_speed_edge()) {
        goto clock_or_timer_error;
    }
    LP_WOREVT1 = (uint8_t)(SLEEP_COMPARE >> 8);
    LP_WOREVT0 = (uint8_t)SLEEP_COMPARE;
    LP_WORIRQ = EVENT0_MASK;
    LP_STIF = 0;

    dma_abort();
    LP_DMAIRQ = 0x1eu;
    addr = (uint16_t)sleep_dma;
    LP_DMA0CFGH = (uint8_t)(addr >> 8);
    LP_DMA0CFGL = (uint8_t)addr;
    LP_DMAARM = 0x01u;
    if (!wait_low_speed_edge()) {
        goto clock_or_timer_error;
    }

#ifdef IMAGE_FD_WAKE
    LP_P1IFG = (uint8_t)~FD_MASK;
    LP_P1IF = 0;
    LP_IEN2 = PORT1_IRQ;
#endif
    ++power_report.entries;
    LP_MEMCTR = saved_cache | CACHE_DISABLE;
    LP_IEN0 = GLOBAL_IRQ | TIMER_IRQ;
    enter_pm2();
    goto restore;

clock_or_timer_error:
    ++power_report.errors;
    available = 0;

restore:
    LP_IEN0 = 0;
    LP_IEN2 = 0;
    if (LP_WORIRQ & 0x01u) {
        wake_reason |= WAKE_TIMER;
    }
    LP_WORIRQ = 0;
    LP_STIF = 0;
    LP_MEMCTR = saved_cache;
    dma_abort();
    LP_DMAIRQ = 0x1eu;
    LP_DMA0CFGH = saved_desc_high;
    LP_DMA0CFGL = saved_desc_low;
    power_report.last_wake = wake_reason;
    if (wake_reason & WAKE_TIMER) {
        ++power_report.timer_wakes;
    } else {
        /* An early external edge may wake before crystal power-down guard
           time (3 ms reference crystal). Timer 1 is still on the RC clock. */
        LP_T1CTL = 0x0du;
        delay_ticks(450u);
    }
    if (wake_reason & WAKE_PORT1) {
        ++power_report.port1_wakes;
    }

    LP_SLEEP &= (uint8_t)~(CLOCK_PD | 0x03u);
    /* About 1.7 ms on the faster end of HFRC board tolerances before using
       the XOSC_STB flag. See the premature assertion erratum. */
    LP_T1CTL = 0x0du;
    delay_ticks(200u);
    if (!clock_start()) {
        ++power_report.errors;
        available = 0;
        return 0;
    }
    return 1;
}
