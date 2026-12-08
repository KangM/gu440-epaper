#ifndef IMAGE_CC2510_LED_H
#define IMAGE_CC2510_LED_H

#include <stdint.h>

/* P2.1 is the white LED low-side gate, P2.2 enables the TPS61023 boost that
   feeds the common anode. The RGB gates sit on P1.5/P1.7/P1.6, which the flash
   USART also uses, so the colour animation only runs while the flash rail is
   down. */
void led_init(void);
void led_boot_animation(void);
void led_window_blink(void);
void led_breath_start(void);
void led_breath_poll(void);
uint8_t led_breathing(void);

#endif
