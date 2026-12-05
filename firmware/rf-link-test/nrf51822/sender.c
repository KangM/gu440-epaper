#include <stdint.h>

/* Peripheral register offsets follow the Nordic nRF51 reference manual. */
#define REG32(base, offset) (*(volatile uint32_t *)((base) + (offset)))

#define CLOCK_BASE 0x40000000u
#define CLOCK_HFCLKSTART REG32(CLOCK_BASE, 0x000u)
#define CLOCK_HFCLKSTARTED REG32(CLOCK_BASE, 0x100u)
#define CLOCK_XTALFREQ REG32(CLOCK_BASE, 0x550u)

#define RADIO_BASE 0x40001000u
#define RADIO_TXEN REG32(RADIO_BASE, 0x000u)
#define RADIO_RXEN REG32(RADIO_BASE, 0x004u)
#define RADIO_DISABLE REG32(RADIO_BASE, 0x010u)
#define RADIO_END REG32(RADIO_BASE, 0x10Cu)
#define RADIO_DISABLED REG32(RADIO_BASE, 0x110u)
#define RADIO_SHORTS REG32(RADIO_BASE, 0x200u)
#define RADIO_PACKETPTR REG32(RADIO_BASE, 0x504u)
#define RADIO_FREQUENCY REG32(RADIO_BASE, 0x508u)
#define RADIO_TXPOWER REG32(RADIO_BASE, 0x50Cu)
#define RADIO_MODE REG32(RADIO_BASE, 0x510u)
#define RADIO_PCNF0 REG32(RADIO_BASE, 0x514u)
#define RADIO_PCNF1 REG32(RADIO_BASE, 0x518u)
#define RADIO_BASE0 REG32(RADIO_BASE, 0x51Cu)
#define RADIO_BASE1 REG32(RADIO_BASE, 0x520u)
#define RADIO_PREFIX0 REG32(RADIO_BASE, 0x524u)
#define RADIO_TXADDRESS REG32(RADIO_BASE, 0x52Cu)
#define RADIO_RXADDRESSES REG32(RADIO_BASE, 0x530u)
#define RADIO_CRCCNF REG32(RADIO_BASE, 0x534u)

#define TIMER0_BASE 0x40008000u
#define TIMER0_START REG32(TIMER0_BASE, 0x000u)
#define TIMER0_CLEAR REG32(TIMER0_BASE, 0x00Cu)
#define TIMER0_CAPTURE3 REG32(TIMER0_BASE, 0x04Cu)
#define TIMER0_COMPARE0 REG32(TIMER0_BASE, 0x140u)
#define TIMER0_COMPARE1 REG32(TIMER0_BASE, 0x144u)
#define TIMER0_COMPARE2 REG32(TIMER0_BASE, 0x148u)
#define TIMER0_SHORTS REG32(TIMER0_BASE, 0x200u)
#define TIMER0_MODE REG32(TIMER0_BASE, 0x504u)
#define TIMER0_BITMODE REG32(TIMER0_BASE, 0x508u)
#define TIMER0_PRESCALER REG32(TIMER0_BASE, 0x510u)
#define TIMER0_CC0 REG32(TIMER0_BASE, 0x540u)
#define TIMER0_CC1 REG32(TIMER0_BASE, 0x544u)
#define TIMER0_CC2 REG32(TIMER0_BASE, 0x548u)
#define TIMER0_CC3 REG32(TIMER0_BASE, 0x54Cu)

#define GPIO_BASE 0x50000000u
#define GPIO_OUTSET REG32(GPIO_BASE, 0x508u)
#define GPIO_OUTCLR REG32(GPIO_BASE, 0x50Cu)
#define GPIO_DIRSET REG32(GPIO_BASE, 0x518u)

enum {
    CYCLE_US = 1100000,
    ACK_WINDOW_US = 60000,
    RETRY_INTERVAL_US = 200000,
    MAX_RETRIES = 2,
    RED_FLASH_US = 144000,
    REQUEST_LENGTH = 10,
    REQUEST_MARKER = 0xA7,
    RETRY_MARKER = 0xA6,
    ACK_PAYLOAD_LENGTH = 7,
    RED_LED = 1u << 17,
    RADIO_READY_START = 1u << 0,
    RADIO_END_DISABLE = 1u << 1,
    RADIO_ENDIAN_BIG = 1u << 24,
    NO_SEQUENCE = 0xFFFFFFFFu,
};

/* Fixed SWD diagnostics at 0x20000000, little-endian 32-bit fields. */
static volatile struct {
    uint32_t signature;        /* 0x314B4341, ASCII ACK1 */
    uint32_t sent;             /* Logical requests, counted once each. */
    uint32_t acknowledged;
    uint32_t timed_out;
    uint32_t rejected;
    uint32_t last_sequence;
    uint32_t last_ack_sequence;
    uint32_t last_ack_us;      /* Valid ACK time since this attempt started. */
    uint8_t last_payload[ACK_PAYLOAD_LENGTH]; /* Last complete RX candidate. */
    uint8_t reserved;
    uint32_t retry_transmissions;  /* 0x20000028 */
    uint32_t retry_acknowledged;   /* 0x2000002C */
} diagnostics __attribute__((section(".diagnostics"), used));

_Static_assert(sizeof(diagnostics) == 48, "Unexpected SWD diagnostics layout");

/* EasyDMA shares this RAM buffer with the CPU only while the radio is disabled. */
static volatile uint8_t packet[REQUEST_LENGTH] __attribute__((aligned(4)));

extern uint32_t stack_top;
void reset(void) __attribute__((noreturn));
static void unexpected_exception(void) __attribute__((noreturn));

__attribute__((section(".vectors"), used))
const uintptr_t vectors[16] = {
    [0] = (uintptr_t)&stack_top,
    [1] = (uintptr_t)reset,
    [2] = (uintptr_t)unexpected_exception,
    [3] = (uintptr_t)unexpected_exception,
    [11] = (uintptr_t)unexpected_exception,
    [14] = (uintptr_t)unexpected_exception,
    [15] = (uintptr_t)unexpected_exception,
};

static void unexpected_exception(void)
{
    for (;;) {
        __asm volatile("wfi");
    }
}

static void start_clock(void)
{
    CLOCK_XTALFREQ = 0xFFu; /* Board's 16 MHz crystal. */
    CLOCK_HFCLKSTARTED = 0;
    CLOCK_HFCLKSTART = 1;
    while (CLOCK_HFCLKSTARTED == 0) {
    }
}

static void configure_radio(void)
{
    RADIO_FREQUENCY = 2;  /* 2400 MHz + 2 MHz. */
    RADIO_TXPOWER = 0;    /* 0 dBm. */
    RADIO_MODE = 2;       /* Nrf_250Kbit GFSK. */
    RADIO_PCNF0 = 0;      /* No S0, LENGTH or S1 fields. */
    RADIO_BASE0 = 0xAAAAAAAAu;
    /* Address bytes are always sent least-significant bit first. Logical
       RX address 1 matches D3 91 41 on air in MSB-first notation. */
    RADIO_BASE1 = 0x89CB0000u;
    RADIO_PREFIX0 = 0x82AAu;
    RADIO_TXADDRESS = 0;
    RADIO_RXADDRESSES = 1u << 1;
    RADIO_CRCCNF = 0;
    RADIO_SHORTS = RADIO_READY_START | RADIO_END_DISABLE;
}

static void start_timer(void)
{
    TIMER0_MODE = 0;
    TIMER0_BITMODE = 3;   /* 32-bit timer. */
    TIMER0_PRESCALER = 4; /* 16 MHz / 16 = 1 MHz. */
    TIMER0_CC0 = CYCLE_US;
    TIMER0_SHORTS = 1;    /* COMPARE[0] clears the count for the next cycle. */
    TIMER0_CLEAR = 1;
    TIMER0_START = 1;
}

static uint32_t send_packet(uint16_t sequence, uint8_t marker)
{
    uint8_t sequence_low = (uint8_t)sequence;
    uint8_t sequence_high = (uint8_t)(sequence >> 8);
    packet[0] = 0xD3;
    packet[1] = 0x91;
    packet[2] = 'E';
    packet[3] = 'P';
    packet[4] = 'A';
    packet[5] = 'P';
    packet[6] = sequence_low;
    packet[7] = sequence_high;
    packet[8] = marker;
    packet[9] = 'E' ^ 'P' ^ 'A' ^ 'P' ^ sequence_low ^ sequence_high ^ marker;

    /* Logical TX address 0 still extends the alternating preamble. */
    RADIO_PCNF1 = RADIO_ENDIAN_BIG | (3u << 16)
        | (REQUEST_LENGTH << 8) | REQUEST_LENGTH;
    RADIO_DISABLED = 0;
    RADIO_PACKETPTR = (uintptr_t)packet;
    __asm volatile("dmb" ::: "memory");
    TIMER0_CAPTURE3 = 1;
    uint32_t sent_us = TIMER0_CC3;
    RADIO_TXEN = 1;
    while (RADIO_DISABLED == 0) {
    }
    return sent_us;
}

static uint32_t wait_for_candidate(void)
{
    RADIO_END = 0;
    RADIO_DISABLED = 0;
    RADIO_PACKETPTR = (uintptr_t)packet;
    RADIO_RXEN = 1;
    while (RADIO_DISABLED == 0 && TIMER0_COMPARE2 == 0) {
    }

    if (RADIO_DISABLED == 0) {
        RADIO_DISABLE = 1;
        while (RADIO_DISABLED == 0) {
        }
    }

    __asm volatile("dmb" ::: "memory");
    return RADIO_END;
}

static uint32_t receive_ack(uint16_t sequence, uint32_t sent_us)
{
    RADIO_PCNF1 = RADIO_ENDIAN_BIG | (2u << 16)
        | (ACK_PAYLOAD_LENGTH << 8) | ACK_PAYLOAD_LENGTH;

    while (TIMER0_COMPARE2 == 0 && wait_for_candidate() != 0) {
        TIMER0_CAPTURE3 = 1;
        uint32_t arrival = TIMER0_CC3;
        uint8_t checksum = 'A'; /* The radio address consumed the initial A. */
        for (unsigned i = 0; i < ACK_PAYLOAD_LENGTH; ++i) {
            uint8_t byte = packet[i];
            diagnostics.last_payload[i] = byte;
            checksum ^= byte;
        }

        if (packet[0] == 'C' && packet[1] == 'K' && packet[2] == '!' &&
            packet[3] == (uint8_t)sequence && packet[4] == (uint8_t)(sequence >> 8) &&
            packet[5] == 0x5A && checksum == 0) {
            diagnostics.last_ack_sequence = sequence;
            diagnostics.last_ack_us = arrival - sent_us;
            return 1;
        }

        ++diagnostics.rejected;
    }
    return 0;
}

static uint32_t attempt_request(uint16_t sequence, uint8_t marker)
{
    uint32_t sent_us = send_packet(sequence, marker);
    TIMER0_CC2 = sent_us + ACK_WINDOW_US;
    TIMER0_COMPARE2 = 0;
    return receive_ack(sequence, sent_us);
}

static void wait_until(uint32_t deadline)
{
    TIMER0_CC1 = deadline;
    TIMER0_COMPARE1 = 0;
    while (TIMER0_COMPARE1 == 0) {
    }
}

static void init_diagnostics(void)
{
    diagnostics.signature = 0;
    diagnostics.sent = 0;
    diagnostics.acknowledged = 0;
    diagnostics.timed_out = 0;
    diagnostics.rejected = 0;
    diagnostics.last_sequence = NO_SEQUENCE;
    diagnostics.last_ack_sequence = NO_SEQUENCE;
    diagnostics.last_ack_us = 0;
    for (unsigned i = 0; i < ACK_PAYLOAD_LENGTH; ++i) {
        diagnostics.last_payload[i] = 0;
    }
    diagnostics.reserved = 0;
    diagnostics.retry_transmissions = 0;
    diagnostics.retry_acknowledged = 0;
    diagnostics.signature = 0x314B4341u;
}

void reset(void)
{
    GPIO_OUTSET = RED_LED;
    GPIO_DIRSET = RED_LED;
    init_diagnostics();
    start_clock();
    configure_radio();
    start_timer();

    for (uint16_t sequence = 0;; ++sequence) {
        diagnostics.last_sequence = sequence;
        ++diagnostics.sent;

        uint32_t acknowledged = attempt_request(sequence, REQUEST_MARKER);
        for (unsigned retry = 1; !acknowledged && retry <= MAX_RETRIES; ++retry) {
            /* The tag needs time to finish its white flash and return to RX. */
            wait_until(retry * RETRY_INTERVAL_US);
            ++diagnostics.retry_transmissions;
            acknowledged = attempt_request(sequence, RETRY_MARKER);
            diagnostics.retry_acknowledged += acknowledged;
        }

        if (acknowledged) {
            ++diagnostics.acknowledged;
            GPIO_OUTCLR = RED_LED;
            TIMER0_CAPTURE3 = 1;
            wait_until(TIMER0_CC3 + RED_FLASH_US);
            GPIO_OUTSET = RED_LED;
        } else {
            ++diagnostics.timed_out;
        }

        while (TIMER0_COMPARE0 == 0) {
        }
        TIMER0_COMPARE0 = 0;
    }
}
