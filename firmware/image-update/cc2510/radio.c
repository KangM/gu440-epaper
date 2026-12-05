#include "hardware.h"
#include "radio.h"

/* TI SWRS055G §13. The RF settings match the bench-tested 2402 MHz link. */
__sfr __at (0xE1) RFST;
__sfr __at (0xE9) RFIF;
__sbit __at (0x89) RFTXRXIF;

__xdata __at (0xDF00) volatile uint8_t SYNC1;
__xdata __at (0xDF01) volatile uint8_t SYNC0;
__xdata __at (0xDF02) volatile uint8_t PKTLEN;
__xdata __at (0xDF03) volatile uint8_t PKTCTRL1;
__xdata __at (0xDF04) volatile uint8_t PKTCTRL0;
__xdata __at (0xDF06) volatile uint8_t CHANNR;
__xdata __at (0xDF07) volatile uint8_t FSCTRL1;
__xdata __at (0xDF08) volatile uint8_t FSCTRL0;
__xdata __at (0xDF09) volatile uint8_t FREQ2;
__xdata __at (0xDF0A) volatile uint8_t FREQ1;
__xdata __at (0xDF0B) volatile uint8_t FREQ0;
__xdata __at (0xDF0C) volatile uint8_t MDMCFG4;
__xdata __at (0xDF0D) volatile uint8_t MDMCFG3;
__xdata __at (0xDF0E) volatile uint8_t MDMCFG2;
__xdata __at (0xDF0F) volatile uint8_t MDMCFG1;
__xdata __at (0xDF11) volatile uint8_t DEVIATN;
__xdata __at (0xDF12) volatile uint8_t MCSM2;
__xdata __at (0xDF13) volatile uint8_t MCSM1;
__xdata __at (0xDF14) volatile uint8_t MCSM0;
__xdata __at (0xDF15) volatile uint8_t FOCCFG;
__xdata __at (0xDF24) volatile uint8_t TEST1;
__xdata __at (0xDF2E) volatile uint8_t PA_TABLE0;
__xdata __at (0xDF3B) volatile uint8_t MARCSTATE;

#define RADIO_RX        0x02u
#define RADIO_TX        0x03u
#define RADIO_IDLE      0x04u
#define RADIO_STATE_IDLE 0x01u
#define RADIO_IRQ_SFD   0x01u
#define RADIO_IRQ_DONE  0x10u
#define RADIO_IRQ_RX_ERROR 0x60u
#define RADIO_IRQ_TX_ERROR 0x80u
#define RADIO_TIMEOUT_TICKS 2031u
#define POLL_TICKS 406u
#define DMA_FINISH_TICKS 203u

static uint8_t listening;

/* F08C follows the foreground report at F080. */
__xdata __at (0xf08c) static volatile struct {
    uint16_t rx_frames;
    uint16_t rx_errors;
    uint16_t tx_errors;
    uint8_t last_rx_flags;
    uint8_t last_tx_flags;
} radio_report;

void radio_init(void)
{
    SYNC1 = 0xD3;
    SYNC0 = 0x91;
    PKTLEN = IMG_FRAME_BYTES;
    PKTCTRL1 = 0x00;
    PKTCTRL0 = 0x00; /* Fixed length, software CRC16; no whitening. */
    CHANNR = 0;
    FSCTRL1 = 0x07;
    FSCTRL0 = 0x00;
    FREQ2 = 0x5C;
    FREQ1 = 0x62;
    FREQ0 = 0x76;
    MDMCFG4 = 0x0D;
    MDMCFG3 = 0x3B;
    MDMCFG2 = 0x12;
    MDMCFG1 = 0x32;
    DEVIATN = 0x65;
    MCSM2 = 0x07;
    MCSM1 = 0x00; /* Return to IDLE after a packet. */
    MCSM0 = 0x14;
    FOCCFG = 0x16;
    TEST1 = 0x31;
    PA_TABLE0 = 0xFE;
    radio_report.rx_frames = 0;
    radio_report.rx_errors = 0;
    radio_report.tx_errors = 0;
    radio_report.last_rx_flags = 0;
    radio_report.last_tx_flags = 0;
}

static uint8_t ready(void)
{
    uint16_t start = timer_ticks();
    while ((MARCSTATE & 0x1f) != RADIO_STATE_IDLE) {
        if ((uint16_t)(timer_ticks() - start) >= RADIO_TIMEOUT_TICKS) {
            return 0;
        }
    }
    return 1;
}

void radio_stop(void)
{
    RFST = RADIO_IDLE;
    if (listening) {
        dma_abort();
    }
    listening = 0;
}

#ifdef IMAGE_LOWPOWER
uint8_t radio_sleep_ready(void)
{
    radio_stop();
    return ready();
}
#endif

uint8_t radio_receive(__xdata uint8_t *packet)
{
    uint16_t start;
    uint8_t flags;

    if (!listening) {
        radio_stop();
        if (!ready()) {
            return 0;
        }
        RFIF = 0;
        RFTXRXIF = 0;
        dma_arm_radio_rx(packet, IMG_FRAME_BYTES);
        RFST = RADIO_RX;
        listening = 1;
    }
    start = timer_ticks();
    for (;;) {
        flags = RFIF;
        if (flags & RADIO_IRQ_RX_ERROR) {
            ++radio_report.rx_errors;
            break;
        }
        if (flags & RADIO_IRQ_DONE) {
            start = timer_ticks();
            while (!dma_done() && (uint16_t)(timer_ticks() - start) < DMA_FINISH_TICKS) {
            }
            radio_report.last_rx_flags = flags;
            if (dma_done() && (flags & RADIO_IRQ_SFD)) {
                ++radio_report.rx_frames;
                radio_stop();
                return 1;
            }
            ++radio_report.rx_errors;
            break;
        }
        if ((uint16_t)(timer_ticks() - start) >= POLL_TICKS) {
            /* DMA stays armed when the foreground task yields between polls. */
            return 0;
        }
    }
    radio_report.last_rx_flags = flags;
    radio_stop();
    return 0;
}

uint8_t radio_send(const __xdata uint8_t *packet)
{
    uint16_t start;
    uint8_t flags;
    uint8_t sent;

    radio_stop();
    if (!ready()) {
        return 0;
    }
    delay_ticks(813u); /* Allow the transmitter to change to receive mode. */
    RFTXRXIF = 0;
    RFIF = 0;
    dma_arm(packet, 0xdfd9u, IMG_FRAME_BYTES, 19u);
    start = timer_ticks();
    RFST = RADIO_TX;
    for (;;) {
        flags = RFIF;
        if ((flags & (RADIO_IRQ_DONE | RADIO_IRQ_TX_ERROR)) ||
            (uint16_t)(timer_ticks() - start) >= RADIO_TIMEOUT_TICKS) {
            break;
        }
    }
    sent = dma_done() && (flags & RADIO_IRQ_DONE) && !(flags & RADIO_IRQ_TX_ERROR);
    radio_report.last_tx_flags = flags;
    if (!sent) {
        ++radio_report.tx_errors;
    }
    dma_abort();
    radio_stop();
    return sent;
}
