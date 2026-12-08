#include "hardware.h"
#include "led.h"

/* TI SWRS055G §12.3 port registers. */
__sfr __at (0xf4) LED_P1SEL;
__sfr __at (0xfe) LED_P1DIR;
__sfr __at (0xf5) LED_P2SEL;
__sfr __at (0xff) LED_P2DIR;
__sbit __at (0x95) LED_RED;   /* P1.5, flash SCK */
__sbit __at (0x96) LED_BLUE;  /* P1.6, flash MOSI */
__sbit __at (0x97) LED_GREEN; /* P1.7, flash MISO */
__sbit __at (0xa1) LED_WHITE; /* P2.1, white low-side gate */
__sbit __at (0xa2) LED_BOOST; /* P2.2, TPS61023 EN */

#define RGB_MASK 0xe0u
#define LED_MASK 0x06u
/* 26 MHz / 128 keeps Timer 1 at 203 counts per millisecond. */
#define TICKS_PER_MS 203u
#define PWM_STEPS 32u
#define PWM_TICK 2u
/* One colour step is 62 PWM periods, about 19.5 ms. */
#define STEP_PERIODS 62u
#define BREATH_PERIODS 47u /* about 14.8 ms per poll */

static uint8_t breath_on;
static uint8_t breath_level;
static uint8_t breath_dir;
static uint8_t breath_hold;

static void wait_ms(uint8_t delay)
{
    while (delay--) {
        delay_ticks(TICKS_PER_MS);
    }
}

/* Software PWM over one colour, one step of the ramp at a time. */
static void pwm_periods(uint8_t red, uint8_t green, uint8_t blue, uint8_t periods)
{
    uint8_t period;
    uint8_t step;

    while (periods--) {
        for (step = 0; step < PWM_STEPS; ++step) {
            LED_RED = step < red;
            LED_GREEN = step < green;
            LED_BLUE = step < blue;
            delay_ticks(PWM_TICK);
        }
    }
}

void led_init(void)
{
    LED_WHITE = 0;
    LED_BOOST = 0;
    LED_P2SEL &= (uint8_t)~LED_MASK;
    LED_P2DIR |= LED_MASK;
    LED_P1SEL &= (uint8_t)~RGB_MASK;
    LED_P1DIR &= (uint8_t)~RGB_MASK;
}

/* One full hue lap, red to yellow to green to cyan to blue to magenta. */
void led_boot_animation(void)
{
    uint8_t index;
    uint8_t segment;
    uint8_t level;
    uint8_t red;
    uint8_t green;
    uint8_t blue;

    LED_P1SEL &= (uint8_t)~RGB_MASK;
    LED_P1DIR |= RGB_MASK;
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    LED_BOOST = 1;
    wait_ms(3); /* TPS61023 soft start */

    for (index = 0; index < 96u; ++index) {
        segment = (uint8_t)(index >> 4);
        level = (uint8_t)((index & 15u) * 2u);
        red = 0;
        green = 0;
        blue = 0;
        switch (segment) {
        case 0:
            red = 30u;
            green = level;
            break;
        case 1:
            red = (uint8_t)(30u - level);
            green = 30u;
            break;
        case 2:
            green = 30u;
            blue = level;
            break;
        case 3:
            green = (uint8_t)(30u - level);
            blue = 30u;
            break;
        case 4:
            red = level;
            blue = 30u;
            break;
        default:
            red = 30u;
            blue = (uint8_t)(30u - level);
            break;
        }
        pwm_periods(red, green, blue, STEP_PERIODS);
    }

    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    LED_BOOST = 0;
    /* Hand the pins back to the flash USART; spi_flash_open reprograms them. */
    LED_P1DIR &= (uint8_t)~RGB_MASK;
    LED_P1SEL &= (uint8_t)~RGB_MASK;
}

/* Two white pulses, 45 ms on and 70 ms off, for each receive window. */
void led_window_blink(void)
{
    uint8_t pulse;

    LED_BOOST = 1;
    wait_ms(1);
    for (pulse = 0; pulse < 2u; ++pulse) {
        LED_WHITE = 1;
        delay_ticks((uint16_t)(45u * TICKS_PER_MS));
        LED_WHITE = 0;
        delay_ticks((uint16_t)(70u * TICKS_PER_MS));
    }
    LED_BOOST = 0;
}

void led_breath_start(void)
{
    breath_on = 1;
    breath_level = 0;
    breath_dir = 1;
    breath_hold = 0;
    LED_BOOST = 1;
}

uint8_t led_breathing(void)
{
    return breath_on;
}

/* Roughly 1.8 s of breathing per level sweep. Called from the main loop; the
   caller keeps the controller awake while this is running. */
void led_breath_poll(void)
{
    uint8_t period;
    uint8_t step;

    if (!breath_on) {
        return;
    }
    for (period = 0; period < BREATH_PERIODS; ++period) {
        for (step = 0; step < PWM_STEPS; ++step) {
            LED_WHITE = step < breath_level;
            delay_ticks(PWM_TICK);
        }
    }
    if (++breath_hold < 2u) {
        return;
    }
    breath_hold = 0;
    if (breath_dir) {
        if (++breath_level >= 31u) {
            breath_dir = 0;
        }
    } else if (breath_level) {
        --breath_level;
    } else {
        breath_dir = 1;
    }
}
