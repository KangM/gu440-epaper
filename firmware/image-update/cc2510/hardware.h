#ifndef IMAGE_CC2510_HARDWARE_H
#define IMAGE_CC2510_HARDWARE_H

#include <stdint.h>

uint8_t clock_start(void);
uint16_t timer_ticks(void);
void delay_ticks(uint16_t duration);
uint32_t uptime_ms(void);
void uptime_resume(void);
void dma_arm(const volatile __xdata uint8_t *source, uint16_t dest,
             uint8_t size, uint8_t trigger);
void dma_arm_radio_rx(volatile __xdata uint8_t *destination, uint8_t size);
uint8_t dma_done(void);
void dma_abort(void);

#endif
