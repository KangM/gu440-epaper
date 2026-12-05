#include <stdint.h>

/* CC2510 SWRS055G: Port 1, Port 2 and Timer 1 registers. */
__sfr __at (0xFE) P1DIR;
__sfr __at (0xFF) P2DIR;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;
__sbit __at (0x94) FLASH_CS_N;
__sbit __at (0x95) LED_RED;
__sbit __at (0x96) LED_BLUE;
__sbit __at (0x97) LED_GREEN;
__sbit __at (0xA1) LED_WHITE;
__sbit __at (0xA2) LED_BOOST_EN;

enum { PWM_STEPS = 128, SLOT_TICKS = 96, FADE_FRAMES = 256 };

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} Color;

static const __code Color palette[] = {
    { 78,  0,  0 },
    { 74, 28,  0 },
    { 53, 53,  0 },
    {  0, 74,  0 },
    {  0, 54, 52 },
    {  0,  0, 78 },
    { 40,  0, 68 },
    { 68,  0, 35 },
};

static uint16_t random_state = 0x7CAE;

static uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL; /* Reading the low byte latches the high byte. */
    return ((uint16_t)T1CNTH << 8) | low;
}

static void wait_until(uint16_t start, uint16_t ticks)
{
    while ((uint16_t)(timer_ticks() - start) < ticks) {
    }
}

static uint8_t blend(uint8_t from, uint8_t to, uint16_t frame)
{
    uint16_t weighted = (uint16_t)from * (FADE_FRAMES - frame) +
                        (uint16_t)to * frame;
    return (uint8_t)((weighted + FADE_FRAMES / 2) >> 8);
}

static void show_frame(uint8_t red, uint8_t green, uint8_t blue)
{
    uint16_t start = timer_ticks();
    uint16_t deadline = SLOT_TICKS;

    for (uint8_t phase = 0; phase < PWM_STEPS; ++phase) {
        LED_RED = phase < red;
        LED_GREEN = phase < green;
        LED_BLUE = phase < blue;
        wait_until(start, deadline);
        deadline += SLOT_TICKS;
    }
}

static uint8_t next_color(uint8_t current)
{
    uint8_t feedback = random_state & 1u;
    random_state >>= 1;
    if (feedback)
        random_state ^= 0xB400;

    /* Move to another hue without ever selecting the current one. */
    return (uint8_t)((current + 1 + (random_state >> 8) % 7) & 7);
}

void main(void)
{
    uint8_t current = 0;
    Color from = { 0, 0, 0 };

    LED_WHITE = 0;
    LED_BOOST_EN = 0;
    P2DIR |= 0x06;

    /* Keep the SPI flash deselected while PWM drives the shared RGB pins. */
    FLASH_CS_N = 1;
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    P1DIR |= 0xF0;

    T1CTL = 0x05; /* Free running, default RC clock divided by 8. */
    LED_BOOST_EN = 1;
    wait_until(timer_ticks(), 18000);

    for (;;) {
        const __code Color *target = &palette[current];
        for (uint16_t frame = 0; frame < FADE_FRAMES; ++frame) {
            show_frame(blend(from.red, target->red, frame),
                       blend(from.green, target->green, frame),
                       blend(from.blue, target->blue, frame));
        }
        from.red = target->red;
        from.green = target->green;
        from.blue = target->blue;
        current = next_color(current);
    }
}
