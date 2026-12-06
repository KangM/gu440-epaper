#ifndef IMAGE_CC2510_DISPATCH_H
#define IMAGE_CC2510_DISPATCH_H

#include <stdint.h>

uint8_t image_dispatch(const __xdata uint8_t *request, __xdata uint8_t *reply);
/* NFC frames are wider than radio frames, so the caller states the layout. */
uint8_t image_dispatch_sized(const __xdata uint8_t *request, __xdata uint8_t *reply,
                             uint8_t payload_bytes, uint8_t crc_offset);

#endif
