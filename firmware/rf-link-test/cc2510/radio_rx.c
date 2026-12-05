#include <stdint.h>

/* TI CC2510 SWRS055G: 8051 SFRs and memory-mapped radio registers. */
__sfr __at (0x90) P1;
__sfr __at (0xBE) SLEEP;
__sfr __at (0xC6) CLKCON;
__sfr __at (0xD1) DMAIRQ;
__sfr __at (0xD4) DMA0CFGL;
__sfr __at (0xD5) DMA0CFGH;
__sfr __at (0xD6) DMAARM;
__sfr __at (0xD9) RFD;
__sfr __at (0xE1) RFST;
__sfr __at (0xE2) T1CNTL;
__sfr __at (0xE3) T1CNTH;
__sfr __at (0xE4) T1CTL;
__sfr __at (0xE9) RFIF;
__sfr __at (0xF4) P1SEL;
__sfr __at (0xFE) P1DIR;
__sfr __at (0xFF) P2DIR;
__sbit __at (0x89) RFTXRXIF;
__sbit __at (0xA1) WHITE_LED;
__sbit __at (0xA2) LED_BOOST_EN;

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

#define PACKET_LENGTH 8
#define REQUEST_MARKER 0xA7
#define RETRY_MARKER 0xA6
#define RADIO_RX 0x02
#define RADIO_TX 0x03
#define RADIO_IDLE 0x04
#define RADIO_STATE_IDLE 0x01
#define RADIO_IRQ_DONE 0x10
#define RADIO_IRQ_TIMEOUT 0x20
#define RADIO_IRQ_RX_OVERFLOW 0x40
#define RADIO_IRQ_TX_UNDERFLOW 0x80
#define RADIO_IRQ_SFD 0x01
#define RADIO_IRQ_ERROR (RADIO_IRQ_TIMEOUT | RADIO_IRQ_RX_OVERFLOW)
#define ACK_TIMEOUT_TICKS 2031u  /* 10 ms for calibration and transmission. */

/* Read these 22 bytes at XDATA F080 with the CPU halted. */
typedef struct {
    uint8_t signature;          /* 0xCB */
    uint8_t state;              /* 1 startup, 2 listening, 3 pulsing, 4 sending ACK */
    uint8_t valid_packets;      /* Counters wrap modulo 256. */
    uint8_t rejected_packets;
    uint8_t receive_errors;
    uint8_t last_count;
    uint8_t last_rfif;
    uint8_t last_marcstate;
    uint8_t last_packet[PACKET_LENGTH];
    uint8_t acks_sent;
    uint8_t ack_errors;
    uint8_t ack_bytes_written;
    uint8_t ack_rfif;
    uint8_t ack_marcstate;
    uint8_t ack_dmairq;
} radio_diagnostics_t;

__xdata __at (0xF080) volatile radio_diagnostics_t diagnostics;

static uint8_t packet[PACKET_LENGTH];
__xdata __at (0xF0A0) volatile uint8_t ack_dma_descriptor[8];
__xdata __at (0xF0A8) volatile uint8_t ack_dma_buffer[PACKET_LENGTH];

static void init_diagnostics(void)
{
    uint8_t i;

    diagnostics.signature = 0xCB;
    diagnostics.state = 1;
    diagnostics.valid_packets = 0;
    diagnostics.rejected_packets = 0;
    diagnostics.receive_errors = 0;
    diagnostics.last_count = 0;
    diagnostics.last_rfif = 0;
    diagnostics.last_marcstate = 0;
    diagnostics.acks_sent = 0;
    diagnostics.ack_errors = 0;
    diagnostics.ack_bytes_written = 0;
    diagnostics.ack_rfif = 0;
    diagnostics.ack_marcstate = 0;
    diagnostics.ack_dmairq = 0;
    for (i = 0; i < PACKET_LENGTH; ++i) {
        diagnostics.last_packet[i] = 0;
    }
}

static void init_io_and_clock(void)
{
    WHITE_LED = 0;
    LED_BOOST_EN = 0;
    P2DIR |= 0x06;

    /* Turn off the RGB low-side switches while the anode is powered. */
    P1SEL &= 0x1F;
    P1 &= 0x1F;
    P1DIR |= 0xE0;

    SLEEP &= (uint8_t)~0x04;    /* Power both 26 MHz crystal and RC. */
    while (!(SLEEP & 0x40)) {
    }
    CLKCON &= 0x80;             /* Retain the 32 kHz oscillator choice. */
    while (CLKCON & 0x7F) {
    }
    T1CTL = 0x0D;               /* Free-running Timer 1, 26 MHz / 128. */
}

static uint16_t timer_ticks(void)
{
    uint8_t low = T1CNTL;       /* Read low first to latch the high byte. */
    return ((uint16_t)T1CNTH << 8) | low;
}

static void delay_ticks(uint16_t duration)
{
    uint16_t start = timer_ticks();
    while ((uint16_t)(timer_ticks() - start) < duration) {
    }
}

static void init_radio(void)
{
    SYNC1 = 0xD3;
    SYNC0 = 0x91;
    PKTLEN = PACKET_LENGTH;
    PKTCTRL1 = 0x00;            /* No appended status or address filtering. */
    PKTCTRL0 = 0x00;            /* Fixed length, whitening and radio CRC off. */

    CHANNR = 0;
    FSCTRL1 = 0x07;             /* 177.7 kHz RX IF with the digital DC filter enabled. */
    FSCTRL0 = 0x00;
    FREQ2 = 0x5C;               /* 2402 MHz: round(2402 / 26 * 65536). */
    FREQ1 = 0x62;
    FREQ0 = 0x76;
    MDMCFG4 = 0x0D;             /* 812.5 kHz RX BW and data-rate exponent 13. */
    MDMCFG3 = 0x3B;             /* Data-rate mantissa 59: 249.94 kbaud. */
    MDMCFG2 = 0x12;             /* GFSK, no Manchester, 16/16 sync. */
    MDMCFG1 = 0x32;             /* No FEC, six alternating TX preamble bytes. */
    DEVIATN = 0x65;             /* Nominal ±165 kHz deviation. */
    MCSM2 = 0x07;               /* No RX timeout. */
    MCSM1 = 0x00;               /* Return to IDLE after a packet. */
    MCSM0 = 0x14;               /* Calibrate on entry to RX, keep reserved bits. */
    FOCCFG = 0x16;              /* Enable frequency recovery during preamble. */
    TEST1 = 0x31;               /* Required by the TI register description. */
    PA_TABLE0 = 0xFE;           /* TI table 72 nominal 0 dBm. */

    /* DMA0 copies one ACK byte to the XDATA alias of RFD per radio
       request (SWRS055G §12.5 and §13.4, SWRA164A §4.2). */
    ack_dma_descriptor[0] = 0xF0;  /* Source: ack_dma_buffer at 0xF0A8. */
    ack_dma_descriptor[1] = 0xA8;
    ack_dma_descriptor[2] = 0xDF;  /* Destination: RFD at 0xDFD9. */
    ack_dma_descriptor[3] = 0xD9;
    ack_dma_descriptor[4] = 0;     /* Fixed-length transfer, high length bits. */
    ack_dma_descriptor[5] = PACKET_LENGTH;
    ack_dma_descriptor[6] = 0x13;  /* Byte, single, RADIO trigger 19. */
    ack_dma_descriptor[7] = 0x42;  /* Increment source only, high priority. */
    DMA0CFGH = 0xF0;
    DMA0CFGL = 0xA0;

    ack_dma_buffer[0] = 'A';
    ack_dma_buffer[1] = 'C';
    ack_dma_buffer[2] = 'K';
    ack_dma_buffer[3] = '!';
    ack_dma_buffer[6] = 0x5A;
}

static uint8_t receive_packet(void)
{
    uint8_t count = 0;
    uint8_t flags;
    uint8_t i;

    RFST = RADIO_IDLE;
    while ((MARCSTATE & 0x1F) != RADIO_STATE_IDLE) {
    }
    RFTXRXIF = 0;
    RFIF = 0;
    diagnostics.state = 2;
    RFST = RADIO_RX;

    for (;;) {
        if (RFTXRXIF) {
            uint8_t byte;
            RFTXRXIF = 0;
            byte = RFD;
            if (count < PACKET_LENGTH) {
                packet[count] = byte;
            }
            ++count;
        }

        flags = RFIF;
        if ((flags & (RADIO_IRQ_DONE | RADIO_IRQ_ERROR)) && !RFTXRXIF) {
            break;
        }
    }

    diagnostics.last_count = count;
    diagnostics.last_rfif = flags;
    diagnostics.last_marcstate = MARCSTATE;
    for (i = 0; i < PACKET_LENGTH; ++i) {
        diagnostics.last_packet[i] = i < count ? packet[i] : 0;
    }
    if ((flags & RADIO_IRQ_ERROR) || count != PACKET_LENGTH) {
        ++diagnostics.receive_errors;
        return 0;
    }
    return (flags & RADIO_IRQ_SFD) != 0;
}

static uint8_t packet_checksum(void)
{
    uint8_t checksum = 0;
    uint8_t i;

    for (i = 0; i < PACKET_LENGTH - 1; ++i) {
        checksum ^= packet[i];
    }
    return checksum;
}

static uint8_t packet_is_valid(void)
{
    return packet[0] == 'E' && packet[1] == 'P' && packet[2] == 'A' &&
        packet[3] == 'P' && (packet[6] == REQUEST_MARKER || packet[6] == RETRY_MARKER) &&
        packet_checksum() == packet[PACKET_LENGTH - 1];
}

static void send_ack(void)
{
    uint8_t flags;
    uint8_t dma_flags;
    uint16_t started;

    ack_dma_buffer[4] = packet[4];
    ack_dma_buffer[5] = packet[5];
    ack_dma_buffer[7] = 'A' ^ 'C' ^ 'K' ^ '!' ^ packet[4] ^ packet[5] ^ 0x5A;

    diagnostics.state = 4;
    delay_ticks(813);           /* 4 ms for the sender to enter RX. */
    RFTXRXIF = 0;
    RFIF = 0;
    DMAARM = 0x81;              /* Disarm any previous DMA0 transfer. */
    DMAIRQ = 0x1E;              /* Clear DMA0 only. These flags are R/W0. */
    DMAARM = 0x01;
    started = timer_ticks();   /* Exceeds nine clocks for DMA descriptor load. */
    RFST = RADIO_TX;

    for (;;) {
        flags = RFIF;
        if ((flags & (RADIO_IRQ_DONE | RADIO_IRQ_TX_UNDERFLOW)) ||
            (uint16_t)(timer_ticks() - started) >= ACK_TIMEOUT_TICKS) {
            break;
        }
    }

    flags = RFIF;
    dma_flags = DMAIRQ;
    diagnostics.ack_bytes_written = (dma_flags & 1u) ? PACKET_LENGTH : 0;
    diagnostics.ack_rfif = flags;
    diagnostics.ack_marcstate = MARCSTATE;
    diagnostics.ack_dmairq = dma_flags;
    if ((dma_flags & 1u) && (flags & RADIO_IRQ_DONE) &&
        !(flags & RADIO_IRQ_TX_UNDERFLOW)) {
        ++diagnostics.acks_sent;
    } else {
        RFST = RADIO_IDLE;
        DMAARM = 0x81;
        ++diagnostics.ack_errors;
    }
}

void main(void)
{
    uint16_t last_sequence = 0;
    uint8_t has_last_sequence = 0;

    init_diagnostics();
    init_io_and_clock();
    init_radio();

    for (;;) {
        uint16_t sequence;

        if (!receive_packet()) {
            continue;
        }
        if (!packet_is_valid()) {
            ++diagnostics.rejected_packets;
            continue;
        }

        ++diagnostics.valid_packets;
        send_ack();
        sequence = (uint16_t)packet[4] | ((uint16_t)packet[5] << 8);
        if (packet[6] == RETRY_MARKER && has_last_sequence && sequence == last_sequence) {
            continue;
        }
        last_sequence = sequence;
        has_last_sequence = 1;
        diagnostics.state = 3;
        LED_BOOST_EN = 1;
        delay_ticks(2031);      /* Allow 10 ms for the boost converter. */
        WHITE_LED = 1;
        delay_ticks(20312);     /* 100 ms pulse after a validated packet. */
        WHITE_LED = 0;
        LED_BOOST_EN = 0;
    }
}
