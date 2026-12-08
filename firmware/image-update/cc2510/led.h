#ifndef IMAGE_CC2510_LED_H
#define IMAGE_CC2510_LED_H

#include <stdint.h>

/* P2.1 is the white LED low-side gate, P2.2 enables the TPS61023 boost that
   feeds the common anode. The RGB gates sit on P1.5/P1.6/P1.7, which the flash
   USART also uses, so the caller reports transfers that touch the external NOR
   and the gates are handed back once they finish.

   PWM is generated synchronously on free-running Timer 1: led_poll() emits one
   5 ms frame per call and must therefore be called from the main loop. */
void led_init(void);
void led_boot_animation(void);
void led_poll(uint32_t now, uint8_t busy);
void led_rgb_resume(void);
void led_breath_start(void);
uint8_t led_breathing(void);
uint8_t led_active(void);

#endif
