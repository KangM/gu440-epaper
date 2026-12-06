#ifndef IMAGE_CC2510_PANEL_H
#define IMAGE_CC2510_PANEL_H

#include <stdint.h>

/* Half-refresh: while non-zero, the driver waits hold * 100 ms after BUSY
   drops and cuts the panel supply right there, leaving every pixel part way
   through its black transition. 0 keeps the normal full refresh. One byte
   times a hundred keeps the whole feature inside a few bytes of ROM, which
   the OTA build has none to spare. */
#ifndef IMAGE_ENABLE_OTA
extern __xdata uint8_t panel_hold;
#endif

void panel_init(void);
uint8_t panel_refresh_image(void);
#ifdef PANEL_SELFTEST
uint8_t panel_selftest(void);
#endif

#endif
