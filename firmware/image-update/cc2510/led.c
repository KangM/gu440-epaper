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
#define HUE_STEPS 96u
#define HUE_STEP_MS 20u
#define BREATH_STEP_MS 30u
#ifndef IMAGE_SLEEP_MS
#define IMAGE_SLEEP_MS 5000u
#endif
#define WINDOW_MS IMAGE_SLEEP_MS
#define BLINK_WINDOWS 5u

static volatile uint8_t pwm_phase;
static volatile uint8_t duty_white;
static volatile uint8_t duty_red;
static volatile uint8_t duty_green;
static volatile uint8_t duty_blue;
static uint8_t pwm_running;
static uint8_t rgb_on;
static uint8_t hue_index;
static uint32_t hue_last;
static uint8_t window_count;
static uint32_t window_last;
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
}

static void rgb_pins(void)
{
    LED_P1SEL &= (uint8_t)~RGB_MASK;
    LED_P1DIR |= RGB_MASK;
}

/* One hue lap: red, yellow, green, cyan, blue, magenta, back to red. */
static void hue_apply(uint8_t index)
{
    uint8_t segment = (uint8_t)(index >> 4);
    uint8_t level = (uint8_t)((index & 15u) * 2u);

    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    switch (segment) {
    case 0:
        duty_red = 30u;
        duty_green = level;
        break;
    case 1:
        duty_red = (uint8_t)(30u - level);
        duty_green = 30u;
        break;
    case 2:
        duty_green = 30u;
        duty_blue = level;
        break;
    case 3:
        duty_green = (uint8_t)(30u - level);
        duty_blue = 30u;
        break;
    case 4:
        duty_red = level;
        duty_blue = 30u;
        break;
    default:
        duty_red = 30u;
        duty_blue = (uint8_t)(30u - level);
        break;
    }
}

void led_init(void)
{
    LED_WHITE = 0;
    LED_BOOST = 0;
    LED_P2SEL &= (uint8_t)~LED_MASK;
    LED_P2DIR |= LED_MASK;
    /* Drive the RGB gates low rather than leaving them as inputs: P1INP resets
       with pull-ups enabled, which would turn all three channels on through the
       MOSFETs whenever the boost rail is up. */
    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    rgb_pins();
}

/* Startup lap, then the same engine keeps cycling for as long as the tag runs. */
void led_boot_animation(void)
{
    uint8_t index;

    rgb_pins();
    LED_BOOST = 1;
    pwm_start();
    wait_ms(3); /* TPS61023 soft start */
    for (index = 0; index < HUE_STEPS; ++index) {
        hue_apply(index);
        wait_ms(HUE_STEP_MS);
    }
    hue_index = 0;
    hue_last = uptime_ms();
    rgb_on = 1;
}

/* The flash driver reprograms P1.5/P1.6/P1.7 for its USART, so the gates have
   to be handed back after every transfer that touched the external NOR. */
void led_rgb_resume(void)
{
    if (rgb_on) {
        rgb_pins();
    }
}

uint8_t led_active(void)
{
    return (uint8_t)(rgb_on || breath_on);
}

/* Two white pulses, 45 ms on and 70 ms off, for each receive window. */
void led_window_blink(void)
{
    duty_white = PWM_STEPS;
    wait_ms(45);
    duty_white = 0;
    wait_ms(70);
    duty_white = PWM_STEPS;
    wait_ms(45);
    duty_white = 0;
    wait_ms(70);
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
}

uint8_t led_breathing(void)
{
    return breath_on;
}

/* Advances the hue ring, the receive-window counter and the breathing envelope.
   The PWM itself never stops, so the LEDs stay steady while the main loop is
   busy with flash or radio. `busy` drops the boost rail for the duration of a
   transfer, which also hides the pins being taken over by the flash USART. */
void led_poll(uint32_t now, uint8_t busy)
{
    if (busy) {
        LED_BOOST = 0;
        return;
    }
    led_rgb_resume();
    if (rgb_on || breath_on) {
        LED_BOOST = 1;
    }

    if (rgb_on && (uint32_t)(now - hue_last) >= HUE_STEP_MS) {
        hue_last = now;
        if (++hue_index >= HUE_STEPS) {
            hue_index = 0;
        }
        hue_apply(hue_index);
    }

    if (window_count < BLINK_WINDOWS) {
        if ((uint32_t)(now - window_last) >= WINDOW_MS) {
            window_last = now;
            ++window_count;
            led_window_blink();
            if (window_count == BLINK_WINDOWS) {
                led_breath_start();
            }
        }
    }

    if (breath_on && (uint32_t)(now - breath_last) >= BREATH_STEP_MS) {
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
}
