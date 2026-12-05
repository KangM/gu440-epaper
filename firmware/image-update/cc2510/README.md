# GU440 image receiver

The receiver uses the W25X10CL for staging and image history. Early prototypes used two internal image banks. The regular NFC URL is stored independently in the NFC chip's EEPROM.

Build with SDCC and Python 3. Use `make` for the radio build, `make NFC=1` for the combined bench build, or `make NFC=1 LOWPOWER=1` for the combined low-power build. The build validates reset and interrupt forwarding, the image boundary and the aligned flash commands. [TI CC2510 data sheet, §12.3](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>)

| Flash byte range | Use |
| --- | --- |
| `0x0000–0x07FF` | Boot pages with reset and interrupt forwarding |
| `0x0800–0x5FEF` | Receiver program |
| `0x5FF0–0x5FF3` | Aligned flash DMA write trigger |
| `0x5FF4–0x5FF8` | Aligned flash page erase trigger |
| `0x6000–0x7BFF` | Active image |
| `0x7C00–0x7FFF` | Reserved page containing flash lock bits |

The active image starts with a 1 KiB metadata page. The next six pages hold two 2,756-byte planes. The external Flash stages a new image in `0x00000–0x01FFF`, and uses the four slots in `0x02000–0x09FFF` to retain up to three previous images, with one slot available for copying the active image before a replacement.

The `OTA=1` build puts the installer in the two boot pages. External OTA slots at `0x0A000–0x0FFFF` and `0x10000–0x15FFF` contain a `0x800`-byte header area followed by the candidate and recovery application images respectively. Each image contains exactly `0x5800` bytes. The receiving app authenticates the candidate with the device key in `0x07F0–0x07FF`, prepares a verified snapshot of the old app, and seals the records in that order. The installer validates both records, writes only the internal app pages, and writes the app reset word last. A watchdog protects the new app's startup. The app writes the confirmation marker after initializing, then the watchdog resets it into normal operation. If the trial is unconfirmed, the installer restores the snapshot. A wired programmer can restore the saved complete baseline if the external NOR fails.

The receiver verifies the full incoming image before sealing it in the staging slot and checks the old picture after copying it to history. Only then does it rewrite the active image. The staged copy can complete an interrupted promotion at the next boot. To migrate from the previous dual-bank build, read the 32 KiB internal Flash, verify both image records, and preserve the newest one at `0x6000` when programming the new app. The old firmware and its image records can be recovered from the original dump.

After acknowledging a commit, the target gives the sender 1.25 seconds to retry an ACK that was lost. It then refreshes the screen. Radio reception pauses during the full refresh. A successful refresh sets a separate flash marker. If power is interrupted after commit and before refresh succeeds, the receiver tries the valid image again after reboot.

The low-power build enters PM2 after the idle listening window, shuts down the radio, and releases the NFC supply pin. The sleep timer runs from the calibrated low-speed RC oscillator. After about five seconds by default, the receiver wakes, starts the crystal, listens on 2402 MHz for at least 18 ms, and samples NFC. Active transfers, replies and pending screen refreshes keep it awake. The gateway repeats the initial command across the receive window. NFC image transfer may require holding the phone in place until the next sample. The passive NFC link remains in EEPROM. P1.1 samples allow checking the candidate NFC FD connection. A board with verified FD wiring and an always-on pull-up may build with `FD_WAKE=1` to add a falling-edge wake alongside the timer. [TI power management, §§12.1 and 12.8](<https://www.ti.com/lit/ds/symlink/cc2510.pdf>) · [TI PM2 DMA workaround](<https://www.ti.com/lit/pdf/SWRZ014>)

`make NFC=1 LOWPOWER=1` builds the five-second history firmware. It uses Sleep Timer resolution 1 and an Event 0 compare of 5417 ticks. Use `SLEEP_MS=800` or `SLEEP_MS=1600` to build for the older intervals. Use the paired sender and app to allow sufficient time for the five-second receiver to wake.

`F080` holds a 12-byte receiver diagnostic report. The first two bytes are signature and startup status. Then come two little-endian 16-bit frame counters, the last operation and reply status, and the last transfer ID and byte offset as little-endian 16-bit numbers. In the DMA builds, `F08C` holds three 16-bit radio counters followed by the last receive and transmit RF flags. The frame validation error counter is at `F094`. Raw radio request and reply buffers start at `F0A0` and `F0C0`. The existing screen trace still starts at `F100`. Reset discards transfers that have yet to pass the staged image checks.

An XDATA debugger can read the latest erase attempt at `F096–F09F`. The bytes are signature `E5`, verified page count, error code, `FCTL`, `FADDRH`, `FADDRL`, the little-endian slot or failing byte address, the read-back value, and `CLKCON`. Error codes 1 and 2 mark a busy timeout before and after triggering erase, respectively. Code 3 marks the first byte that failed the erased-page check. Code 0 indicates no error recorded.

In the low-power build, the final row of the C3 `T` dump at `F500` contains the four-byte signature `50 4D 32 01`. The next four little-endian 16-bit values count boots, sleep attempts, timer wakes and FD wakes. The four remaining bytes are clock or timer errors, last wake bits, P1.1 observations without an NFC field, and P1.1 observations with an NFC field. Wake bits use 1 for the timer and 2 for FD. P1.1 observations use 1 for a sampled low and 2 for a sampled high. The debug command resets the receiver and can alter current draw during measurement.
