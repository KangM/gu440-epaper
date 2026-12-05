#ifndef IMAGE_CC2510_RADIO_H
#define IMAGE_CC2510_RADIO_H

#include <stdint.h>
#include "../image_protocol.h"

void radio_init(void);
uint8_t radio_receive(__xdata uint8_t *packet);
uint8_t radio_send(const __xdata uint8_t *packet);
void radio_stop(void);
#ifdef IMAGE_LOWPOWER
uint8_t radio_sleep_ready(void);
#endif

#endif
