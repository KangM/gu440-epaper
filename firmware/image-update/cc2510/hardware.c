#include "hardware.h"

__sfr __at (0xBE) SLEEP;
__sfr __at (0xC6) CLKCON;
__sfr __at (0xD1) DMAIRQ;
__sfr __at (0xD4) DMA0CFGL;
__sfr __at (0xD5) DMA0CFGH;
__sfr __at (0xD6) DMAARM;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;

static volatile __xdata uint8_t descriptor[8];
static uint16_t last_ticks;
static uint16_t fractional_ticks;
static uint32_t milliseconds;

uint8_t clock_start(void)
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
    T1CTL = 0x0d; /* Free running, 26 MHz / 128. */
    uptime_resume();
    return 1;
}

uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL; /* Reading the low byte latches the high byte. */
    return ((uint16_t)T1CNTH << 8) | low;
}

void delay_ticks(uint16_t duration)
{
    uint16_t start = timer_ticks();
    while ((uint16_t)(timer_ticks() - start) < duration) {
    }
}

uint32_t uptime_ms(void)
{
    uint16_t now = timer_ticks();
    uint32_t elapsed = fractional_ticks + (uint32_t)(uint16_t)(now - last_ticks);
    uint16_t advance = elapsed / 203u;

    last_ticks = now;
    fractional_ticks = elapsed - (uint32_t)advance * 203u;
    milliseconds += advance;
    return milliseconds;
}

void uptime_resume(void)
{
    /* Foreground panel work can span several Timer 1 wraps. */
    last_ticks = timer_ticks();
}

void dma_abort(void)
{
    DMAARM = 0x81;
}

static void arm_dma(uint16_t addr, uint16_t dest, uint8_t size,
                    uint8_t trigger, uint8_t flags)
{
    dma_abort();
    DMAIRQ = 0x1e; /* R/W0 flags. Clear channel 0 only. */
    descriptor[0] = (uint8_t)(addr >> 8);
    descriptor[1] = (uint8_t)addr;
    descriptor[2] = (uint8_t)(dest >> 8);
    descriptor[3] = (uint8_t)dest;
    descriptor[4] = 0; /* Fixed length, fits in one byte. */
    descriptor[5] = size;
    descriptor[6] = trigger; /* Byte, single transfer. */
    descriptor[7] = flags;
    addr = (uint16_t)descriptor;
    DMA0CFGH = (uint8_t)(addr >> 8);
    DMA0CFGL = (uint8_t)addr;
    DMAARM = 0x01;
    /* The descriptor needs nine system clocks to load after arming. */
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
}

void dma_arm(const volatile __xdata uint8_t *source, uint16_t dest,
             uint8_t size, uint8_t trigger)
{
    /* Increment source, fixed destination, DMAIRQ, high priority. */
    arm_dma((uint16_t)source, dest, size, trigger, 0x4a);
}

void dma_arm_radio_rx(volatile __xdata uint8_t *destination, uint8_t size)
{
    /* TI SWRA164A §4.2, fixed source RFD, increment destination, high priority. */
    arm_dma(0xdfd9u, (uint16_t)destination, size, 19u, 0x12);
}

uint8_t dma_done(void)
{
    return DMAIRQ & 1u;
}
