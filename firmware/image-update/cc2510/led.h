#ifndef IMAGE_CC2510_LED_H
#define IMAGE_CC2510_LED_H

#include <stdint.h>

/* P2.1 is the white LED low-side gate, P2.2 enables the TPS61023 boost that
   feeds the common anode. The RGB gates sit on P1.5/P1.7/P1.6, which the flash
   USART also uses, so the caller reports transfers that touch the external NOR
   and the gates are handed back once they finish. */
void led_init(void);
void led_boot_animation(void);
void led_poll(uint32_t now, uint8_t busy);
void led_rgb_resume(void);
void led_window_blink(void);
void led_breath_start(void);
uint8_t led_breathing(void);
uint8_t led_active(void);

#endif
