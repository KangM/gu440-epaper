#include <stdint.h>

/* TI CC2510 SWRS055G, Port 1, Port 2 and Timer 1 registers. */
__sfr __at (0x90) P1;
__sfr __at (0xFE) P1DIR;
__sfr __at (0xFF) P2DIR;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;
__sbit __at (0xA1) WHITE_LED;
__sbit __at (0xA2) LED_BOOST_EN;

static uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL; /* Reading the low byte latches the high byte. */
    return ((uint16_t)T1CNTH << 8) | low;
}

static void wait_ticks(uint16_t ticks)
{
    uint16_t start = timer_ticks();
    while ((uint16_t)(timer_ticks() - start) < ticks) {
    }
}

void main(void)
{
    WHITE_LED = 0;
    LED_BOOST_EN = 0;
    P2DIR |= 0x06;

    /* Keep the RGB low-side gates off while the common anode is powered. */
    P1 &= 0x1F;
    P1DIR |= 0xE0;

    /* Free-running Timer 1, /128 at the default roughly 13 MHz RC clock. */
    T1CTL = 0x0D;
    for (;;) {
        LED_BOOST_EN = 1;
        wait_ticks(1000);  /* Allow about 10 ms for LED power to settle. */
        WHITE_LED = 1;
        wait_ticks(40000); /* Visible pulse, about 0.4 s. */
        WHITE_LED = 0;
        LED_BOOST_EN = 0;
        wait_ticks(50000); /* About 0.5 s off. */
    }
}
