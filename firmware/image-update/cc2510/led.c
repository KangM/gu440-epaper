#include "hardware.h"
#include "led.h"

/* TI SWRS055G §12.3 port and timer registers. */
__sfr __at (0xa8) LED_IEN0;
__sfr __at (0xb8) LED_IEN1;
__sfr __at (0x96) LED_T3CTL;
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
/* Timer 3 runs at 26 MHz / 8. An 8-bit overflow every 256 counts is 12.7 kHz,
   so 32 software-PWM steps land at 397 Hz, far above visible flicker. */
#define T3_DIV_8_START_OVFIM 0x74u
#define T3_OVF 0x08u
#define T3IE 0x08u
#define EA 0x80u
#define PWM_STEPS 32u
#define ANIM_STEP_MS 20u
#define BREATH_STEP_MS 30u

static volatile uint8_t pwm_phase;
static volatile uint8_t duty_white;
static volatile uint8_t duty_red;
static volatile uint8_t duty_green;
static volatile uint8_t duty_blue;
static uint8_t pwm_running;
static uint8_t breath_on;
static uint8_t breath_level;
static uint8_t breath_dir;
static uint32_t breath_last;

static void wait_ms(uint8_t delay)
{
    while (delay--) {
        delay_ticks(TICKS_PER_MS);
    }
}

/* The PWM free-runs on the timer, so the main loop only ever writes a duty
   value; nothing here blocks and nothing has to be called at a fixed rate. */
void led_pwm_isr(void) __interrupt (11)
{
    uint8_t phase;

    LED_T3CTL &= (uint8_t)~T3_OVF;
    phase = (uint8_t)(pwm_phase + 1u);
    if (phase >= PWM_STEPS) {
        phase = 0;
    }
    pwm_phase = phase;
    LED_WHITE = phase < duty_white;
    LED_RED = phase < duty_red;
    LED_GREEN = phase < duty_green;
    LED_BLUE = phase < duty_blue;
}

static void pwm_start(void)
{
    if (pwm_running) {
        return;
    }
    pwm_phase = 0;
    /* The rest of the firmware leaves global interrupts off and polls, so the
       frame is enabled here and dropped again in pwm_stop. */
    LED_IEN1 |= T3IE;
    LED_IEN0 |= EA;
    LED_T3CTL = T3_DIV_8_START_OVFIM;
    pwm_running = 1;
}

static void pwm_stop(void)
{
    if (!pwm_running) {
        return;
    }
    LED_T3CTL = 0;
    LED_IEN1 &= (uint8_t)~T3IE;
    LED_IEN0 &= (uint8_t)~EA;
    pwm_running = 0;
    duty_white = 0;
    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
}

void led_init(void)
{
    LED_WHITE = 0;
    LED_BOOST = 0;
    LED_P2SEL &= (uint8_t)~LED_MASK;
    LED_P2DIR |= LED_MASK;
    /* Drive the RGB gates low rather than leaving them as inputs: P1INP resets
       with pull-ups enabled, which turns all three channels on through the
       MOSFETs and leaves the LED glowing after the animation. */
    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    LED_P1SEL &= (uint8_t)~RGB_MASK;
    LED_P1DIR |= RGB_MASK;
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
    LED_BOOST = 1;
    pwm_start();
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
        duty_red = red;
        duty_green = green;
        duty_blue = blue;
        wait_ms(ANIM_STEP_MS);
    }

    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    LED_BOOST = 0;
    wait_ms(1);
    pwm_stop();
    /* Keep driving the gates low so the pull-ups cannot light the LEDs. */
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    LED_P1DIR |= RGB_MASK;
}

/* Two white pulses, 45 ms on and 70 ms off, for each receive window. */
void led_window_blink(void)
{
    LED_BOOST = 1;
    duty_white = PWM_STEPS;
    pwm_start();
    wait_ms(45);
    duty_white = 0;
    wait_ms(70);
    duty_white = PWM_STEPS;
    wait_ms(45);
    duty_white = 0;
    wait_ms(70);
    LED_BOOST = 0;
    pwm_stop();
}

void led_breath_start(void)
{
    if (breath_on) {
        return;
    }
    breath_on = 1;
    breath_level = 0;
    breath_dir = 1;
    breath_last = uptime_ms();
    duty_white = 0;
    LED_BOOST = 1;
    pwm_start();
}

uint8_t led_breathing(void)
{
    return breath_on;
}

/* Only advances the envelope; the PWM itself never stops, so the white LED
   keeps a steady 397 Hz even while the main loop is busy with flash or radio. */
void led_breath_poll(void)
{
    uint32_t now;

    if (!breath_on) {
        return;
    }
    now = uptime_ms();
    if (now - breath_last < BREATH_STEP_MS) {
        return;
    }
    breath_last = now;
    if (breath_dir) {
        if (++breath_level >= PWM_STEPS - 1u) {
            breath_dir = 0;
        }
    } else if (breath_level) {
        --breath_level;
    } else {
        breath_dir = 1;
    }
    duty_white = breath_level;
}
