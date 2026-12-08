/* Current-floor probe. Nothing here serves the product: the image exists only
   to measure how much the board draws with every peripheral held off and the
   core parked in PM2. If the reading is still high, the cause is outside the
   firmware.

   Pin states mirror what panel_init() and spi_flash_close() leave behind:
   panel unpowered, flash unpowered and deselected, RGB gates low, white LED
   and boost enable low. */

#include "hardware.h"
#include "lowpower.h"

__sfr __at (0x80) PORT0;
__sfr __at (0x90) PORT1;
__sfr __at (0xa0) PORT2;
__sfr __at (0xf3) PORT0SEL;
__sfr __at (0xf4) PORT1SEL;
__sfr __at (0xf5) PORT2SEL;
__sfr __at (0xf6) PORT1INP;
__sfr __at (0xfd) PORT0DIR;
__sfr __at (0xfe) PORT1DIR;
__sfr __at (0xff) PORT2DIR;

/* P0: .0 panel power (active low), .1 panel CS, .3 MOSI, .5 clock.
   P1: .0 flash power, .2 panel DC, .4 flash CS, .5/.6/.7 RGB gates.
   P2: .0 panel reset, .1 white LED, .2 boost enable (also the debug pair). */
#define P0_LEVEL 0x03u /* panel off, panel CS high */
#define P0_DIR   0x2bu
#define P1_LEVEL 0x10u /* flash CS high, everything else low */
#define P1_DIR   0xf5u /* P1.1 field detect and P1.3 BUSY stay inputs */
#define P2_LEVEL 0x00u
#define P2_DIR   0x07u
#define P1_PULLS 0x0au /* pull on the two inputs so nothing floats */

void main(void)
{
    /* Levels first, then the direction bits, so no gate glitches on the way. */
    PORT0SEL = 0;
    PORT1SEL = 0;
    PORT2SEL = 0;
    PORT0 = P0_LEVEL;
    PORT1 = P1_LEVEL;
    PORT2 = P2_LEVEL;
    PORT0DIR = P0_DIR;
    PORT1DIR = P1_DIR;
    PORT2DIR = P2_DIR;
    PORT1INP = P1_PULLS;

    lowpower_init();
    if (!clock_start()) {
        for (;;) {
        }
    }
    /* Wakes every IMAGE_SLEEP_MS, does nothing, goes straight back. */
    for (;;) {
        lowpower_sleep();
    }
}
