#ifndef IMAGE_CC2510_LED_H
#define IMAGE_CC2510_LED_H

#include <stdint.h>

/* P2.1 is the white LED low-side gate, P2.2 enables the TPS61023 boost that
   feeds the common anode. The RGB gates sit on P1.5/P1.6/P1.7, which the flash
   USART also uses, so the caller reports what the tag is doing: 0 idle (colour
   ring), 1 writing the external NOR (solid green), 2 refreshing the panel
   (solid blue).

   PWM is generated synchronously on free-running Timer 1: led_poll() emits one
   2.5 ms frame per call and must therefore be called from the main loop. */
void led_init(void);
/* Latched "solid white on": three colours off, white at full duty, boost on,
   and led_poll() keeps re-emitting that same frame. Used once the auto-off pin
   has been handed to the base board, so a dark lamp can only mean the rail is
   gone. */
void led_hold_on(void);
void led_boot_animation(void);
void led_poll(uint32_t now, uint8_t stage);
void led_settings_changed(void);
void led_rgb_resume(void);
void led_breath_start(void);
uint8_t led_breathing(void);
uint8_t led_active(void);

#endif
