#ifndef IMAGE_CC2510_PANEL_H
#define IMAGE_CC2510_PANEL_H

#include <stdint.h>

/* Half-refresh: while non-zero, the driver stops the waveform hold_ms after
   BUSY drops and cuts the panel supply right there, leaving every pixel part
   way through its black transition. 0 keeps the normal full refresh. */
extern __xdata uint16_t panel_hold_ms;

void panel_init(void);
uint8_t panel_refresh_image(void);

#endif
