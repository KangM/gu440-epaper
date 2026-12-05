#include "../cc2510/hardware.h"
#include "../image_protocol.h"
#include "nfc_transport.h"

__sfr __at (0xf3) BENCH_P0SEL;
__sfr __at (0xfd) BENCH_P0DIR;
__sbit __at (0x80) BENCH_PANEL_POWER_N;

/* UART-free transport check. Observe the packet and reply over the same CC
   debug path used for the existing GU440 probes. No panel, radio or Flash writes. */
volatile __xdata __at (0xf100) uint8_t nfc_bench_report[80];
static __xdata uint8_t request[IMG_FRAME_BYTES];
static __xdata uint8_t reply[IMG_FRAME_BYTES];

static void seal_reply(void)
{
    uint8_t i;
    uint8_t bit;
    uint16_t crc = 0xffffu;
    for (i = 0; i < IMG_CRC_OFFSET; ++i) {
        crc ^= (uint16_t)reply[i] << 8;
        for (bit = 0; bit < 8u; ++bit) {
            crc = (crc & 0x8000u) ? (crc << 1) ^ 0x1021u : crc << 1;
        }
    }
    reply[IMG_CRC_OFFSET] = (uint8_t)crc;
    reply[IMG_CRC_OFFSET + 1u] = (uint8_t)(crc >> 8);
}

void main(void)
{
    uint8_t i;
    BENCH_PANEL_POWER_N = 1;
    BENCH_P0SEL &= (uint8_t)~0x01u;
    BENCH_P0DIR |= 0x01u;
    for (i = 0; i < sizeof(nfc_bench_report); ++i) {
        nfc_bench_report[i] = 0;
    }
    nfc_bench_report[0] = 'N';
    nfc_bench_report[1] = 'F';
    nfc_bench_report[2] = 'C';
    nfc_bench_report[3] = '1';
    if (!clock_start()) {
        nfc_bench_report[4] = 0xe0u;
        while (1) {
        }
    }
    nfc_init();
    nfc_bench_report[4] = 1;
    for (;;) {
        if (!nfc_poll(request)) {
            continue;
        }
        ++nfc_bench_report[5];
        for (i = 0; i < IMG_FRAME_BYTES; ++i) {
            nfc_bench_report[16 + i] = request[i];
            reply[i] = request[i];
        }
        reply[0] = 'A';
        reply[1] = 'C';
        reply[2] = 'K';
        reply[3] = '1';
        reply[IMG_STATUS_OFFSET] = request[IMG_OP_OFFSET] == IMG_OP_STATUS ?
                                    IMG_OK : IMG_BAD_ARGUMENT;
        seal_reply();
        nfc_bench_report[6] = nfc_reply(reply);
        for (i = 0; i < IMG_FRAME_BYTES; ++i) {
            nfc_bench_report[48 + i] = reply[i];
        }
    }
}
