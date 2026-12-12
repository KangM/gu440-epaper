#include "dispatch.h"
#include "hardware.h"
#include "image_store.h"
#include "panel.h"
#include "radio.h"
#ifdef IMAGE_ENABLE_LED
#include "led.h"
#include "settings.h"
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

#ifdef IMAGE_AUTO_OFF
/* 底板的关机电路认低电平，这里只负责到点把它拉下去。
   P0.2 是这颗芯片上唯一真正空着的脚：P0.3/P0.5 是面板 SPI，P0.4/P0.6 是
   NFC 的总线，P1.0 管闪存与 NFC 供电，P1.1 是 FD 采样输入，P1.2~P1.7 归
   面板与闪存，P2.0 是面板复位，P2.1/P2.2 是白灯与升压。
   P0.2 既不做外设（P0SEL 只置了 0x28），也不在任何 P0DIR/P0INP 掩码里。 */
__sfr __at (0x80) OFF_P0;      /* P0 data: byte access, P0.2 must not be a bit */
__sfr __at (0x8f) OFF_P0INP;   /* 1 = three-state input, 0 = pull-up/down */
__sfr __at (0xf3) OFF_P0SEL;
__sfr __at (0xfd) OFF_P0DIR;

#ifndef IMAGE_AUTO_OFF_S
#define IMAGE_AUTO_OFF_S 100
#endif

/* 关机分三段走，每段都能在板子上用眼睛分开：
   0 待机（P0.2 全程三态） -> 1 白光稳定亮 1 s -> 2 P0.2 输出高 1.5 s
   -> 3 放开回三态。第 1 段是预告，也是"固件还活着"的凭据：只要灯还亮着，
   就能确定 MCU 没被断电；灯一灭，就只能是底板把 3.3 V 切了。 */
#define OFF_WARN_MS 1000UL
#define OFF_PULSE_MS 1500UL

static uint32_t off_at;
static uint32_t off_warn_at;
static uint32_t off_pulse_at;
static uint8_t off_state;
static uint8_t off_enabled = 1;

/* Key 是底板的按键输入，空闲时被上拉到电池电压（满电 4.2 V），而这里只有
   3.3 V。P0.2 只要参与这个电平就没好事：驱动高会和电池顶在一起，内部上拉
   也会把 Key 压在 3.3 V 附近，芯片就认不出"松开"，于是开不了机。所以平时
   必须放成真三态（P0INP 置位），一点都不碰 Key。 */
static void off_pin_idle(void)
{
    OFF_P0 |= 0x04;                 /* 锁存先回高，切方向时不产生下降沿 */
    OFF_P0DIR &= (uint8_t)~0x04;
    OFF_P0INP |= 0x04;              /* 三态：无上拉、无下拉 */
}

static void off_release(void)
{
    off_pin_idle();
}

/* 模拟一次按下。Key 是低有效，中间隔了一颗 NMOS 低边开关，所以这里是
   P0.2 输出高 -> MOS 导通 -> Key 被拉到地。反过来接二极管不行：二极管
   只认电位，分不出"MCU 主动拉低"和"MCU 没电时对地"，断电那一下照样会把
   Key 钳住，开机就永远不成立。 */
static void off_press(void)
{
    OFF_P0INP &= (uint8_t)~0x04;    /* 回推挽，才能驱动 MOS 栅极 */
    OFF_P0 |= 0x04;                 /* 锁存高 */
    OFF_P0DIR |= 0x04;              /* 输出高：MOS 导通，Key 落地 */
}

static void off_init(void)
{
    if (IMAGE_AUTO_OFF_S == 0) {
        off_enabled = 0;             /* 0 表示不启用，灯与主循环照常跑 */
        return;
    }
    OFF_P0SEL &= (uint8_t)~0x04;
    off_pin_idle();
    off_at = uptime_ms() + (uint32_t)IMAGE_AUTO_OFF_S * 1000UL;
}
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
/* 0 idle, 1 writing the external NOR, 2 refreshing the panel. */
static uint8_t led_stage(void)
{
    if (image_receiving()) {
        return 1;
    }
    return (uint8_t)(image_refresh_pending() ? 2u : 0u);
}
#endif

void main(void)
{
#ifdef IMAGE_AUTO_OFF
    /* 最早把 Key 放成三态：开机后到 off_init() 之间也不能挂在上拉上。 */
    off_pin_idle();
#endif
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
#ifdef IMAGE_AUTO_OFF
    /* 从时钟起来开始算，开机动画也算在这段里。 */
    off_init();
#endif
#ifdef IMAGE_ENABLE_LED
    /* Light settings live in the external NOR, so they have to be read before
       the boot animation decides what to show. Timer 1 is already running,
       which the flash driver needs for its waits. */
    settings_init();
    led_settings_changed();
    /* Colour lap before the image store and its shared pins come up. */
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

#ifdef IMAGE_AUTO_OFF
        /* 关机流程一旦开始，主循环就只干这一件事：不再收帧、不再跑 NFC，
           免得把一次刷新切在半路。三段各管一个定时器。 */
        if (off_state) {
            now = uptime_ms();
            if (off_state == 1) {
                if ((uint32_t)(now - off_warn_at) >= OFF_WARN_MS) {
                    off_press();        /* 白光已经亮够 1 s，给 Key 高电平 */
                    off_pulse_at = now;
                    off_state = 2;
                }
            } else if (off_state == 2 &&
                       (uint32_t)(now - off_pulse_at) >= OFF_PULSE_MS) {
                off_release();          /* 脉冲收回，不能一直压着 Key */
                off_state = 3;
            }
#ifdef IMAGE_ENABLE_LED
            led_poll(now, 0);           /* 白光常亮：灯灭只可能来自断电 */
#endif
            continue;
        }
#endif

#ifdef IMAGE_ENABLE_LED
        /* Colour ring, receive-window counter and breathing envelope. While the
           tag is busy the ring gives way to a solid stage colour, because the
           RGB gates are the flash USART pins and cannot be modulated then. */
        led_poll(uptime_ms(), led_stage());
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
#ifdef IMAGE_AUTO_OFF
        /* 到点先把白光点亮，1 s 之后才真正去动 Key。传输和刷屏进行中先不动，
           避免把一次刷新切在半路。 */
        if (off_enabled && !off_state && now >= off_at &&
            !image_receiving() && !image_refresh_pending()) {
            radio_stop();
#ifdef IMAGE_ENABLE_LED
            led_hold_on();          /* 白光稳定常亮：断电前的 1 s 预告 */
#endif
            off_warn_at = now;
            off_state = 1;
        }
#endif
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
            && !led_active()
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
        }
#endif
    }
}
