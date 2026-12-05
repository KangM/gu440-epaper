#ifndef IMAGE_CC2510_STORE_H
#define IMAGE_CC2510_STORE_H

#include <stdint.h>
#include "../image_protocol.h"

void image_store_init(void);
uint8_t image_begin(uint16_t id, uint32_t crc);
uint8_t image_data(uint16_t id, uint16_t offset,
                   const __xdata uint8_t *bytes, uint8_t length);
uint8_t image_commit(uint16_t id);
uint8_t image_status(uint16_t id, __xdata uint8_t *phase);
uint8_t image_info(__xdata uint16_t *id, __xdata uint32_t *crc);
uint8_t image_history_ready(void);
uint8_t image_history_info(uint8_t index, __xdata uint16_t *id, __xdata uint32_t *crc);
uint8_t image_history_restore(uint16_t new_id, uint16_t history_id, uint32_t crc);
void image_abort(void);
uint8_t image_receiving(void);
uint8_t image_refresh_pending(void);
uint8_t image_read(uint16_t offset, __xdata uint8_t *bytes, uint8_t length);
uint32_t image_crc32_update(uint32_t crc, const __xdata uint8_t *source, uint8_t length);
void image_refresh_complete(uint8_t succeeded);

#endif
