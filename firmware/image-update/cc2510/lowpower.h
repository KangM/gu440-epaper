#ifndef IMAGE_CC2510_LOWPOWER_H
#define IMAGE_CC2510_LOWPOWER_H

#include <stdint.h>

void lowpower_init(void);
uint8_t lowpower_available(void);
uint8_t lowpower_sleep(void);
/* Field sample values are unknown, absent, and present, respectively. */
void lowpower_observe_fd(uint8_t field);
void lowpower_timer_isr(void) __interrupt (5);
#ifdef IMAGE_FD_WAKE
void lowpower_fd_isr(void) __interrupt (15);
#endif

#endif
