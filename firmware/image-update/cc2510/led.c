#include "hardware.h"
#include "led.h"
#include "settings.h"

/* Port registers only. TI SWRS055G §12.3. Everything here mirrors
   firmware/rgb-drift/rgb_drift.c, which is the reference implementation the
   hardware was validated with: free-running Timer 1, synchronous PWM phases,
   no interrupts. The CC2510 has no hardware PWM on P1.5/P1.6/P1.7, and an
   interrupt-driven variant needs the Timer 3 vector, which is easy to get
   wrong and silently never fires. */
__sfr __at (0xfe) LED_P1DIR;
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
/* One PWM frame is 32 phases of 16 ticks (79 us): 394 Hz carrier, 2.5 ms per
   frame. The slot has to stay well above the ~40 clocks the four bit writes
   and the compare loop need, otherwise the duty resolution collapses. */
#define PWM_STEPS 32u
#define SLOT_TICKS 16u
#define HUE_MAX 30u
#define HUE_STEPS 96u
#define HUE_STEP_UNIT_MS 10u
#define HUE_FRAMES 4u
#define BREATH_STEP_MS 25u
#define BLINK_ON_MS 45u
#define BLINK_OFF_MS 70u
#define BLINK_WINDOWS 5u
#ifndef IMAGE_SLEEP_MS
#define IMAGE_SLEEP_MS 5000u
#endif
#define WINDOW_MS IMAGE_SLEEP_MS

static uint8_t duty_red;
static uint8_t duty_green;
static uint8_t duty_blue;
static uint8_t duty_white;
/* brightness folded into PWM units, so the per-frame scaling stays 16 bit */
static uint8_t bright = PWM_STEPS;
static uint8_t hue_index;
static uint32_t hue_at;
static uint8_t window_count;
static uint32_t window_at;
static uint8_t blink_step;
static uint32_t blink_at;
static uint8_t breath_on;
static uint8_t breath_level;
static uint8_t breath_dir;
static uint32_t breath_at;

static void wait_ms(uint8_t delay)
{
    while (delay--) {
        delay_ticks(TICKS_PER_MS);
    }
}

static void wait_until(uint16_t start, uint16_t ticks)
{
    while ((uint16_t)(timer_ticks() - start) < ticks) {
    }
}

static void rgb_dir(void)
{
    /* P1SEL stays alone: spi_flash_open() sets it for the USART and
       spi_flash_close() clears it again. Touching P1SEL here would either
       steal the bus from the flash or leave the gates hanging as inputs,
       where P1INP's pull-ups would turn all three channels on. */
    LED_P1DIR |= RGB_MASK;
}

static void rgb_off(void)
{
    LED_RED = 0;
    LED_GREEN = 0;
    LED_BLUE = 0;
    LED_WHITE = 0;
}

static uint8_t percent_duty(uint8_t percent)
{
    return (uint8_t)(((uint16_t)percent * PWM_STEPS + 50u) / 100u);
}

/* Applies the brightness multiplier to a duty already in PWM units. */
static uint8_t scaled(uint8_t value)
{
    return (uint8_t)(((uint16_t)value * bright + (PWM_STEPS / 2u)) / PWM_STEPS);
}

/* Six hue segments, 16 steps each: red, yellow, green, cyan, blue, magenta.
   level runs 0..HUE_MAX and HUE_MAX is 15*2, so the ramps meet exactly at the
   segment joins; the subtraction is clamped anyway because an unsigned
   underflow here means "phase < 254" and the channel goes 100% on for a step,
   which reads as a flash of the wrong colour. */
static void hue_apply(uint8_t index)
{
    uint8_t segment = (uint8_t)(index >> 4);
    uint8_t level = (uint8_t)((index & 15u) * 2u);

    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    switch (segment) {
    case 0:
        duty_red = HUE_MAX;
        duty_green = level;
        break;
    case 1:
        duty_red = (uint8_t)(HUE_MAX > level ? HUE_MAX - level : 0u);
        duty_green = HUE_MAX;
        break;
    case 2:
        duty_green = HUE_MAX;
        duty_blue = level;
        break;
    case 3:
        duty_green = (uint8_t)(HUE_MAX > level ? HUE_MAX - level : 0u);
        duty_blue = HUE_MAX;
        break;
    case 4:
        duty_red = level;
        duty_blue = HUE_MAX;
        break;
    default:
        duty_red = HUE_MAX;
        duty_blue = (uint8_t)(HUE_MAX > level ? HUE_MAX - level : 0u);
        break;
    }
}

static uint8_t hue_period_ms(void)
{
    return (uint8_t)((uint16_t)light.period * HUE_STEP_UNIT_MS);
}

/* Emits one complete frame and blocks for its 2.5 ms. The caller runs it once
   per main-loop pass, so the light is continuous; if the loop is slow the
   brightness dips uniformly instead of flickering. */
static void frame(void)
{
    uint16_t start = timer_ticks();
    uint16_t deadline = SLOT_TICKS;
    uint8_t red = scaled(duty_red);
    uint8_t green = scaled(duty_green);
    uint8_t blue = scaled(duty_blue);
    uint8_t white = scaled(duty_white);
    uint8_t phase;

    for (phase = 0; phase < PWM_STEPS; ++phase) {
        LED_RED = phase < red;
        LED_GREEN = phase < green;
        LED_BLUE = phase < blue;
        LED_WHITE = phase < white;
        wait_until(start, deadline);
        deadline = (uint16_t)(deadline + SLOT_TICKS);
    }
}

/* Set once the auto-off pin has been pulled low. The base board answers with a
   2 s low-level check and cuts 3.3 V, so the light has to stay solidly on: dark
   must then be caused by the rail disappearing, not by the firmware. Breathing
   is out because its near-black notch reads as "off" to the eye. */
static uint8_t hold_on;

void led_hold_on(void)
{
    hold_on = 1;
    rgb_dir();
    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    duty_white = PWM_STEPS;
    LED_BOOST = 1;
    frame();
}

void led_init(void)
{
    LED_WHITE = 0;
    LED_BOOST = 0;
    rgb_off();
    LED_P2DIR |= LED_MASK;
    rgb_dir();
    duty_red = 0;
    duty_green = 0;
    duty_blue = 0;
    duty_white = 0;
}

/* Recomputes the brightness multiplier and rebuilds the duties after the
   settings changed over NFC. */
void led_settings_changed(void)
{
    bright = percent_duty(light.brightness);
    if (light.flags & IMG_LIGHT_RING) {
        hue_apply(hue_index);
    } else {
        duty_red = percent_duty(light.red);
        duty_green = percent_duty(light.green);
        duty_blue = percent_duty(light.blue);
    }
}

/* One colour lap at boot, before the flash rail and its shared pins come up. */
void led_boot_animation(void)
{
    uint8_t index;
    uint8_t repeat;

    hue_at = uptime_ms();
    window_at = hue_at;
    if (!(light.flags & IMG_LIGHT_ON)) {
        rgb_off();
        return;
    }
    rgb_dir();
    LED_BOOST = 1;
    wait_ms(3); /* TPS61023 soft start */
    duty_white = 0;
    if (light.flags & IMG_LIGHT_RING) {
        for (index = 0; index < HUE_STEPS; ++index) {
            hue_apply(index);
            for (repeat = 0; repeat < HUE_FRAMES; ++repeat) {
                frame();
            }
        }
    } else {
        led_settings_changed();
        for (repeat = 0; repeat < HUE_STEPS; ++repeat) {
            frame();
        }
    }
    hue_index = 0;
    hue_at = uptime_ms();
    window_at = hue_at;
}

/* The flash driver reprograms P1.5/P1.6/P1.7 for its USART and clears the
   direction bits when it closes, so the gates have to be claimed again. */
void led_rgb_resume(void)
{
    rgb_dir();
}

uint8_t led_active(void)
{
    return (uint8_t)(light.flags & IMG_LIGHT_ON);
}

void led_breath_start(void)
{
    if (breath_on) {
        return;
    }
    breath_on = 1;
    breath_level = 0;
    breath_dir = 1;
    breath_at = uptime_ms();
}

uint8_t led_breathing(void)
{
    return breath_on;
}

/* Advances the hue ring, the receive-window counter, the white pulse train and
   the breathing envelope, then emits one PWM frame.

   `stage` is 0 while idle, 1 while an image is being written to the external
   NOR and 2 while the panel is refreshing. Those two replace the rotation with
   a solid colour: green for the transfer, blue for the refresh. Programming the
   NOR needs P1.5/P1.6/P1.7 for the USART, so the pin state only holds between
   the driver's open/close pairs; the refresh never touches the bus, so blue is
   perfectly steady. */
void led_poll(uint32_t now, uint8_t stage)
{
    if (hold_on) {
        /* 白光满占空比常亮，三色全灭：亮 = 3.3 V 还在，灭 = 底板切电。 */
        rgb_dir();
        duty_red = 0;
        duty_green = 0;
        duty_blue = 0;
        duty_white = PWM_STEPS;
        LED_BOOST = 1;
        frame();
        return;
    }

    if (!(light.flags & IMG_LIGHT_ON)) {
        rgb_off();
        LED_BOOST = 0;
        return;
    }

    if (stage) {
        rgb_dir();
        LED_RED = 0;
        LED_GREEN = stage == 1u;
        LED_BLUE = stage == 2u;
        LED_WHITE = 0;
        LED_BOOST = 1;
        /* No PWM frame here: keeping the loop fast matters more than exact
           brightness while a transfer is in flight. Postpone the indicators so
           the white pulses do not fire in the middle of one. */
        window_at = now;
        if (blink_step) {
            blink_at = now;
        }
        return;
    }
    rgb_dir();

    if ((light.flags & IMG_LIGHT_RING) &&
        (uint32_t)(now - hue_at) >= hue_period_ms()) {
        hue_at = now;
        if (++hue_index >= HUE_STEPS) {
            hue_index = 0;
        }
        hue_apply(hue_index);
    }

    if (light.flags & IMG_LIGHT_WHITE) {
        if (window_count < BLINK_WINDOWS &&
            (uint32_t)(now - window_at) >= WINDOW_MS) {
            window_at = now;
            ++window_count;
            blink_step = 1;
            blink_at = now;
        }

        if (blink_step) {
            uint8_t hold = (blink_step & 1u) ? BLINK_ON_MS : BLINK_OFF_MS;
            if ((uint32_t)(now - blink_at) >= hold) {
                blink_at = now;
                if (++blink_step > 4u) {
                    blink_step = 0;
                    if (window_count >= BLINK_WINDOWS) {
                        led_breath_start();
                    }
                }
            }
        }

        if (breath_on && (uint32_t)(now - breath_at) >= BREATH_STEP_MS) {
            breath_at = now;
            if (breath_dir) {
                if (++breath_level >= PWM_STEPS - 1u) {
                    breath_dir = 0;
                }
            } else if (breath_level) {
                --breath_level;
            } else {
                breath_dir = 1;
            }
        }

        if (blink_step) {
            duty_white = (uint8_t)(((blink_step & 1u) != 0u) ? PWM_STEPS : 0u);
        } else if (breath_on) {
            duty_white = breath_level;
        } else {
            duty_white = 0;
        }
    } else {
        blink_step = 0;
        breath_on = 0;
        duty_white = 0;
    }

    if (!(duty_red | duty_green | duty_blue | duty_white)) {
        rgb_off();
        if (!(light.flags & IMG_LIGHT_RING)) {
            LED_BOOST = 0;
        }
        return;
    }
    LED_BOOST = 1;
    frame();
}
