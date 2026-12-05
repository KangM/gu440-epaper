#ifndef GU440_OTA_H
#define GU440_OTA_H

#include <stdint.h>

void ota_trial_feed(void);
void ota_init(void);
void ota_tick(uint16_t now);
uint8_t ota_busy(void);
uint8_t ota_process(uint8_t op, uint16_t id, uint16_t position,
                    const __xdata uint8_t *data, __xdata uint8_t *response);

#endif
