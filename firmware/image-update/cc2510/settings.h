#ifndef IMAGE_CC2510_SETTINGS_H
#define IMAGE_CC2510_SETTINGS_H

#include <stdint.h>

#include "../image_protocol.h"

/* Light settings pushed over NFC (or the radio link) with IMG_OP_SETTINGS.
   The tag keeps a copy in the external NOR so they survive a battery swap. */
struct light_settings {
    uint8_t flags;      /* IMG_LIGHT_ON / RING / WHITE */
    uint8_t brightness; /* 0..100 % */
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t period;     /* ring step in 10 ms units */
};

extern __xdata struct light_settings light;

/* Loads the stored settings, or the defaults when nothing valid is found.
   Needs Timer 1 running, because the flash driver times its waits with it. */
void settings_init(void);
/* Copies the payload into `light`, clamps it and persists it. Returns 0 when
   the value was applied but could not be written to the NOR. */
uint8_t settings_apply(const __xdata uint8_t *payload);
void settings_dump(__xdata uint8_t *payload);

#endif
