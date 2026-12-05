#ifndef OTA_AUTH_H
#define OTA_AUTH_H

#include <stdint.h>

uint8_t ota_authorize_begin(uint16_t id, uint32_t crc, const __xdata uint8_t *tag);
/* Call with the SPI flash open and the complete candidate present. */
uint8_t ota_authorize_image(uint16_t id, uint32_t crc, const __xdata uint8_t *tag);

#endif
