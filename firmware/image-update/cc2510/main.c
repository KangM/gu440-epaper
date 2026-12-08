#include "dispatch.h"
#include "hardware.h"
#include "image_store.h"
#include "panel.h"
#include "radio.h"
#ifdef IMAGE_ENABLE_LED
#include "led.h"
#endif
#ifdef IMAGE_ENABLE_OTA
#include "ota.h"
#endif

#ifdef IMAGE_ENABLE_NFC
#include "../nfc/nfc_transport.h"
#endif
#ifdef IMAGE_LOWPOWER
#include "lowpower.h"
#endif

#define STAGING_IDLE_MS 8000UL
#define COMMIT_GUARD_MS 1250UL
#define RADIO_LISTEN_MS 18UL

/* C3 can inspect this report at F080 independently of the panel trace at F100. */
struct receiver_report {
    uint8_t signature;
    uint8_t initialized;
    uint16_t valid_frames;
    uint16_t sent_frames;
    uint8_t op;
    uint8_t status;
    uint16_t id;
    uint16_t offset;
};

__xdata __at (0xf080) static volatile struct receiver_report report;
__xdata __at (0xf094) static volatile uint16_t bad_frames;
__xdata __at (0xf0a0) static uint8_t request[IMG_FRAME_BYTES];
__xdata __at (0xf0c0) static uint8_t reply[IMG_FRAME_BYTES];
#ifdef IMAGE_ENABLE_NFC
static __xdata uint8_t nfc_request[NFC_FRAME_BYTES];
static __xdata uint8_t nfc_response[NFC_FRAME_BYTES];
#endif
static uint32_t last_stage;
static uint32_t commit_at;
#ifdef IMAGE_LOWPOWER
static uint32_t listen_at;
#endif
#ifdef IMAGE_ENABLE_LED
/* Windows after boot that get the two-pulse signal before breathing starts. */
#define LED_BLINK_WINDOWS 5u
static uint8_t window_count;
#endif

#ifdef IMAGE_RF_CAPTURE
#define CAPTURE_FRAMES 7u
#define CAPTURE_RECORD_BYTES (IMG_FRAME_BYTES + 2u)
__xdata __at (0xf400) static volatile uint8_t capture_header[16];
__xdata __at (0xf410) static volatile uint8_t capture_frames[CAPTURE_FRAMES * CAPTURE_RECORD_BYTES];

static void capture_init(void)
{
    uint8_t i;
    for (i = 0; i < sizeof(capture_header); ++i) {
        capture_header[i] = 0;
    }
    capture_header[0] = 'R';
    capture_header[1] = 'X';
    capture_header[2] = 'D';
    capture_header[3] = 1;
}

static void capture_request(void)
{
    uint8_t offset = capture_header[4] * CAPTURE_RECORD_BYTES;
    uint8_t i;
    uint16_t tick = timer_ticks();

    capture_frames[offset++] = (uint8_t)tick;
    capture_frames[offset++] = (uint8_t)(tick >> 8);
    for (i = 0; i < IMG_FRAME_BYTES; ++i) {
        capture_frames[offset + i] = request[i];
    }
    ++capture_header[4];
    if (capture_header[4] == CAPTURE_FRAMES) {
        capture_header[4] = 0;
    }
    if (capture_header[5] < CAPTURE_FRAMES) {
        ++capture_header[5];
    }
    if (!++capture_header[6]) {
        ++capture_header[7];
    }
    if (request[0] == 'E' && request[1] == 'P' && request[2] == 'D' && request[3] == '1') {
        if (!++capture_header[8]) {
            ++capture_header[9];
        }
    }
}
#endif

static uint8_t dispatch_sized(const __xdata uint8_t *input, __xdata uint8_t *output,
                              uint8_t payload_bytes, uint8_t crc_offset)
{
    if (!image_dispatch_sized(input, output, payload_bytes, crc_offset)) {
        ++bad_frames;
        return 0;
    }
    ++report.valid_frames;
    report.op = input[IMG_OP_OFFSET];
    report.status = output[IMG_STATUS_OFFSET];
    report.id = (uint16_t)input[IMG_ID_OFFSET] |
                ((uint16_t)input[IMG_ID_OFFSET + 1u] << 8);
    report.offset = (uint16_t)input[IMG_POSITION_OFFSET] |
                    ((uint16_t)input[IMG_POSITION_OFFSET + 1u] << 8);
    if (report.status == IMG_OK) {
        if (report.op == IMG_OP_BEGIN || report.op == IMG_OP_DATA) {
            last_stage = uptime_ms();
        }
        if (report.op == IMG_OP_COMMIT || report.op == IMG_OP_RESTORE) {
            commit_at = uptime_ms();
        }
    }
    return 1;
}

static uint8_t dispatch(const __xdata uint8_t *input, __xdata uint8_t *output)
{
    return dispatch_sized(input, output, IMG_PAYLOAD_BYTES, IMG_CRC_OFFSET);
}

#ifdef IMAGE_ENABLE_LED
/* Runs once per receive window: five windows of two white pulses, then the
   breathing indicator takes over. */
static void led_window_tick(void)
{
    if (window_count >= LED_BLINK_WINDOWS) {
        return;
    }
    ++window_count;
    led_window_blink();
    if (window_count == LED_BLINK_WINDOWS) {
        led_breath_start();
    }
}
#endif

void main(void)
{
#ifdef IMAGE_ENABLE_OTA
    ota_trial_feed();
#endif
    panel_init();
#ifdef IMAGE_ENABLE_LED
    led_init();
#endif
    report.signature = 0xd8u;
    report.initialized = 0;
    report.valid_frames = 0;
    report.sent_frames = 0;
    report.op = 0;
    report.status = 0;
    report.id = 0;
    report.offset = 0;
    bad_frames = 0;
#ifdef IMAGE_LOWPOWER
    lowpower_init();
#endif
    if (!clock_start()) {
        for (;;) {
        }
    }
#ifdef IMAGE_ENABLE_LED
    /* Colour lap before the flash rail and its shared pins come up. */
    led_boot_animation();
#endif
#ifdef PANEL_SELFTEST
    /* The experiment owns the glass until the next power cycle. */
    panel_selftest();
    for (;;) {
    }
#endif
#ifdef IMAGE_ENABLE_OTA
    ota_trial_feed();
#endif
    image_store_init();
    uptime_resume();
    radio_init();
#ifdef IMAGE_RF_CAPTURE
    capture_init();
#endif
#ifdef IMAGE_ENABLE_NFC
    nfc_init();
#endif
#ifdef IMAGE_ENABLE_OTA
    ota_trial_feed();
    ota_init();
#endif
    commit_at = uptime_ms();
#ifdef IMAGE_LOWPOWER
    listen_at = commit_at;
#endif
    report.initialized = 1;

    for (;;) {
        uint32_t now;

#ifdef IMAGE_ENABLE_LED
        /* Drives one PWM slice; returns immediately when not breathing. Skip it
           while a transfer or refresh is in flight so the 15 ms slices do not
           stretch the NFC and radio polling interval. */
        if (!image_receiving() && !image_refresh_pending()) {
            led_breath_poll();
        }
#endif
        if (radio_receive(request)) {
#ifdef IMAGE_RF_CAPTURE
            capture_request();
#endif
            if (dispatch(request, reply) && radio_send(reply)) {
                ++report.sent_frames;
#ifdef IMAGE_LOWPOWER
                listen_at = uptime_ms();
#endif
            }
        }
#ifdef IMAGE_ENABLE_NFC
        if (nfc_poll(nfc_request)) {
            /* Flash writes and radio transfer share the DMA channel. */
            radio_stop();
            if (
#ifdef IMAGE_ENABLE_OTA
                nfc_request[IMG_OP_OFFSET] < IMG_OP_FW_BEGIN &&
#endif
                dispatch_sized(nfc_request, nfc_response,
                               nfc_payload_bytes(), nfc_crc_offset())) {
                nfc_reply(nfc_response);
            }
        }
#ifdef IMAGE_LOWPOWER
        lowpower_observe_fd(nfc_field_sample());
#endif
#endif
        now = uptime_ms();
#ifdef IMAGE_ENABLE_OTA
        ota_tick(now);
#endif
        if (image_receiving() && now - last_stage >= STAGING_IDLE_MS) {
            image_abort();
        }
        if (image_refresh_pending() && now - commit_at >= COMMIT_GUARD_MS) {
#ifdef IMAGE_ENABLE_NFC
            if (nfc_reply_pending()) {
                continue;
            }
            nfc_pause();
#endif
            radio_stop();
            image_refresh_complete(panel_refresh_image());
            uptime_resume();
#ifdef IMAGE_LOWPOWER
            now = uptime_ms();
            listen_at = now;
#endif
        }
#ifdef IMAGE_LOWPOWER
        /* Receiver stays active for an admitted transfer, any pending screen
           refresh and the wake window. A phone can extend the wake window. */
        if (lowpower_available() && now - listen_at >= RADIO_LISTEN_MS &&
            !image_receiving() && !image_refresh_pending()
#ifdef IMAGE_ENABLE_OTA
            && !ota_busy()
#endif
#ifdef IMAGE_ENABLE_NFC
            && !nfc_awake()
#endif
#ifdef IMAGE_ENABLE_LED
            && !led_breathing()
#endif
            && radio_sleep_ready()) {
#ifdef IMAGE_ENABLE_NFC
            if (!nfc_prepare_sleep()) {
                continue;
            }
#endif
            if (!lowpower_sleep()) {
                for (;;) {
                }
            }
#ifdef IMAGE_ENABLE_NFC
            nfc_wake();
#endif
            listen_at = uptime_ms();
#ifdef IMAGE_ENABLE_LED
            led_window_tick();
#endif
        }
#endif
    }
}
