#include <stddef.h>
#include <stdint.h>

#include "../image_protocol.h"

/* nRF51 Reference Manual v3.0, CLOCK, RADIO, and TIMER. */
#define REG32(base, offset) (*(volatile uint32_t *)((base) + (offset)))

#define CLOCK_BASE 0x40000000u
#define CLOCK_HFCLKSTART REG32(CLOCK_BASE, 0x000u)
#define CLOCK_HFCLKSTOP REG32(CLOCK_BASE, 0x004u)
#define CLOCK_HFCLKSTARTED REG32(CLOCK_BASE, 0x100u)
#define CLOCK_XTALFREQ REG32(CLOCK_BASE, 0x550u)

#define RADIO_BASE 0x40001000u
#define RADIO_TXEN REG32(RADIO_BASE, 0x000u)
#define RADIO_RXEN REG32(RADIO_BASE, 0x004u)
#define RADIO_DISABLE REG32(RADIO_BASE, 0x010u)
#define RADIO_END REG32(RADIO_BASE, 0x10cu)
#define RADIO_DISABLED REG32(RADIO_BASE, 0x110u)
#define RADIO_SHORTS REG32(RADIO_BASE, 0x200u)
#define RADIO_PACKETPTR REG32(RADIO_BASE, 0x504u)
#define RADIO_FREQUENCY REG32(RADIO_BASE, 0x508u)
#define RADIO_TXPOWER REG32(RADIO_BASE, 0x50cu)
#define RADIO_MODE REG32(RADIO_BASE, 0x510u)
#define RADIO_PCNF0 REG32(RADIO_BASE, 0x514u)
#define RADIO_PCNF1 REG32(RADIO_BASE, 0x518u)
#define RADIO_BASE0 REG32(RADIO_BASE, 0x51cu)
#define RADIO_BASE1 REG32(RADIO_BASE, 0x520u)
#define RADIO_PREFIX0 REG32(RADIO_BASE, 0x524u)
#define RADIO_TXADDRESS REG32(RADIO_BASE, 0x52cu)
#define RADIO_RXADDRESSES REG32(RADIO_BASE, 0x530u)
#define RADIO_CRCCNF REG32(RADIO_BASE, 0x534u)
#define RADIO_STATE REG32(RADIO_BASE, 0x550u)
#define RADIO_POWER REG32(RADIO_BASE, 0xffcu)

#define TIMER0_BASE 0x40008000u
#define TIMER0_START REG32(TIMER0_BASE, 0x000u)
#define TIMER0_CLEAR REG32(TIMER0_BASE, 0x00cu)
#define TIMER0_CAPTURE3 REG32(TIMER0_BASE, 0x04cu)
#define TIMER0_SHORTS REG32(TIMER0_BASE, 0x200u)
#define TIMER0_MODE REG32(TIMER0_BASE, 0x504u)
#define TIMER0_BITMODE REG32(TIMER0_BASE, 0x508u)
#define TIMER0_PRESCALER REG32(TIMER0_BASE, 0x510u)
#define TIMER0_CC3 REG32(TIMER0_BASE, 0x54cu)

enum {
    HOST_MAGIC = 0x31445045u, /* "EPD1" */
    HOST_VERSION = 1,
    HOST_PUSH = 1,
    HOST_QUERY = 2,
    HOST_HISTORY = 3,
    HOST_RESTORE = 4,
    HOST_FW_BEGIN = 5,
    HOST_FW_DATA = 6,
    HOST_FW_COMMIT = 7,
    HOST_FW_STATUS = 8,
    HOST_FEATURE_OTA = 1u << 0,
    HOST_BOOT = 0,
    HOST_IDLE = 1,
    HOST_BUSY = 2,
    HOST_DONE = 3,
    HOST_FAILED = 4,
    HOST_OK = 0,
    HOST_ARGUMENT = 1,
    HOST_IMAGE_CRC = 2,
    HOST_ACK_TIMEOUT = 3,
    HOST_REMOTE = 4,
    HOST_RADIO = 5,
    HOST_CLOCK = 6,
    HOST_COMMAND = 7,
    NO_ACK = 0xff,
    NO_PHASE = 0xff,
    TX_BYTES = IMG_FRAME_BYTES + 2,
    RX_BYTES = IMG_FRAME_BYTES - 1,
    RADIO_READY_START = 1u << 0,
    RADIO_END_DISABLE = 1u << 1,
    RADIO_BIG_ENDIAN = 1u << 24,
    CLOCK_TIMEOUT_US = 25000,
    RADIO_TIMEOUT_US = 10000,
    ACK_TIMEOUT_DATA_US = 60000,
    ACK_TIMEOUT_CONTROL_US = 800000,
    ACK_TIMEOUT_FW_COMMIT_US = 20000000,
    CC_RX_SETTLE_US = 5000,
    /* Cover two nominal 5-second receiver wake cycles plus clock margin. */
    WAKE_TIMEOUT_US = 12000000,
    WAKE_INTERVAL_US = 9300,
    WAKE_INTERVAL_JITTER = 0x1ff,
    WAKE_RADIO_MARGIN_US = 200,
    /* A whole image needs hundreds of ACKs, so a short burst of interference
       must not discard the entire staged update. */
    PUSH_ATTEMPTS = 16,
};

/* At 0x20000000. The host writes input fields and stores command last. */
struct host_mailbox {
    uint32_t magic;
    uint32_t command;
    uint32_t state;
    uint32_t transfer_id;
    uint32_t image_size;
    uint32_t image_crc32;
    uint32_t progress;
    uint32_t attempts;
    uint32_t last_op;
    uint32_t ack_status;
    uint32_t error;
    uint32_t receiver_phase;
    uint32_t finished_id;
    uint32_t version;
    uint32_t chunk_offset;  /* Host input for HOST_FW_DATA. */
    uint32_t features;      /* Sender capabilities, reserved in legacy builds. */
};

_Static_assert(sizeof(struct host_mailbox) == 64, "Unexpected sender mailbox size");
_Static_assert(offsetof(struct host_mailbox, command) == 0x04, "Unexpected command offset");
_Static_assert(offsetof(struct host_mailbox, progress) == 0x18, "Unexpected progress offset");
_Static_assert(offsetof(struct host_mailbox, version) == 0x34, "Unexpected version offset");
_Static_assert(offsetof(struct host_mailbox, chunk_offset) == 0x38, "Unexpected chunk offset field");
_Static_assert(offsetof(struct host_mailbox, features) == 0x3c, "Unexpected feature offset");
_Static_assert(IMG_TOTAL_BYTES == 2 * IMG_PLANE_BYTES, "Unexpected image geometry");

static volatile struct host_mailbox mailbox __attribute__((section(".mailbox"), used));
/* At 0x20000100. The host owns this storage while the mailbox is available. */
static volatile uint8_t image[IMG_TOTAL_BYTES] __attribute__((section(".host_image"), used));
/* EasyDMA requires this buffer to be in RAM. It is accessed only while radio is disabled. */
static volatile uint8_t radio_packet[TX_BYTES] __attribute__((aligned(4)));
static uint8_t request[IMG_FRAME_BYTES];
static uint32_t jitter_state;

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

static void barrier(void)
{
    __asm volatile("dmb" ::: "memory");
}

static void start_timer(void)
{
    TIMER0_MODE = 0;
    TIMER0_BITMODE = 3;   /* Free-running 32-bit counter. */
    TIMER0_PRESCALER = 4; /* 1 MHz from the 16 MHz clock. */
    TIMER0_SHORTS = 0;
    TIMER0_CLEAR = 1;
    TIMER0_START = 1;
}

static uint32_t now_us(void)
{
    TIMER0_CAPTURE3 = 1;
    return TIMER0_CC3;
}

static uint8_t before(uint32_t deadline)
{
    /* All intervals are shorter than half the 32-bit timer period. */
    return (deadline - now_us() - 1u) < 0x7fffffffu;
}

static uint8_t wait_event(volatile uint32_t *event, uint32_t deadline)
{
    while (*event == 0 && before(deadline)) {
    }
    return *event != 0;
}

static uint8_t start_crystal(void)
{
    CLOCK_XTALFREQ = 0xffu; /* This board has a 16 MHz crystal. */
    CLOCK_HFCLKSTARTED = 0;
    CLOCK_HFCLKSTART = 1;
    return wait_event(&CLOCK_HFCLKSTARTED, now_us() + CLOCK_TIMEOUT_US);
}

static void configure_radio(void)
{
    RADIO_POWER = 1;
    RADIO_FREQUENCY = 2;  /* 2402 MHz. */
    RADIO_TXPOWER = 0;    /* 0 dBm. */
    RADIO_MODE = 2;       /* Nordic 250 kbit/s GFSK. */
    RADIO_PCNF0 = 0;      /* No S0, LENGTH, or S1 fields. */
    RADIO_BASE0 = 0xaaaaaaaau;
    /* Addresses are sent LSB first. RX address 1 consumes D3 91 41 on air. */
    RADIO_BASE1 = 0x89cb0000u;
    RADIO_PREFIX0 = 0x82aau;
    RADIO_TXADDRESS = 0;
    RADIO_RXADDRESSES = 1u << 1;
    RADIO_CRCCNF = 0;     /* Shared frame CRC is calculated in software. */
    RADIO_SHORTS = RADIO_READY_START | RADIO_END_DISABLE;
}

static void set_packet_layout(uint32_t address_bytes, uint32_t payload_bytes)
{
    RADIO_PCNF1 = RADIO_BIG_ENDIAN | (address_bytes << 16) |
                  (payload_bytes << 8) | payload_bytes;
    RADIO_END = 0;
    RADIO_DISABLED = 0;
    (void)RADIO_DISABLED;
    RADIO_PACKETPTR = (uintptr_t)radio_packet;
    barrier();
}

static uint8_t disable_radio(void)
{
    if (RADIO_STATE == 0) {
        return 1;
    }
    RADIO_DISABLED = 0;
    (void)RADIO_DISABLED;
    RADIO_DISABLE = 1;
    return wait_event(&RADIO_DISABLED, now_us() + RADIO_TIMEOUT_US);
}

static uint8_t transmit(void)
{
    radio_packet[0] = 0xd3;
    radio_packet[1] = 0x91;
    for (unsigned i = 0; i < IMG_FRAME_BYTES; ++i) {
        radio_packet[2 + i] = request[i];
    }

    /* Logical TX address 0 extends the alternating preamble across four bytes. */
    set_packet_layout(3, TX_BYTES);
    RADIO_TXEN = 1;
    return wait_event(&RADIO_DISABLED, now_us() + RADIO_TIMEOUT_US) && RADIO_END != 0;
}

static void write_le16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
}

static uint16_t read_le16(const uint8_t *src)
{
    return (uint16_t)src[0] | ((uint16_t)src[1] << 8);
}

static void write_le32(uint8_t *dst, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) {
        dst[i] = (uint8_t)(value >> (8u * i));
    }
}

static uint16_t frame_crc(const uint8_t *buffer)
{
    uint16_t crc = 0xffffu;
    for (unsigned i = 0; i < IMG_CRC_OFFSET; ++i) {
        crc ^= (uint16_t)buffer[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

static uint32_t image_crc32(void)
{
    uint32_t crc = 0xffffffffu;
    for (unsigned i = 0; i < IMG_TOTAL_BYTES; ++i) {
        crc ^= image[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
        }
    }
    return crc ^ 0xffffffffu;
}

static uint8_t accept_reply(uint16_t id, uint16_t position, uint8_t op)
{
    uint8_t reply[IMG_FRAME_BYTES];
    const char *magic = IMG_REPLY_MAGIC;
    reply[0] = (uint8_t)magic[0]; /* First character is part of the RX address. */
    barrier();
    for (unsigned i = 1; i < IMG_FRAME_BYTES; ++i) {
        reply[i] = radio_packet[i - 1];
    }

    for (unsigned i = 1; i < IMG_MAGIC_BYTES; ++i) {
        if (reply[i] != (uint8_t)magic[i]) {
            return 0;
        }
    }
    if (reply[IMG_OP_OFFSET] != op || read_le16(reply + IMG_ID_OFFSET) != id ||
        read_le16(reply + IMG_POSITION_OFFSET) != position ||
        read_le16(reply + IMG_CRC_OFFSET) != frame_crc(reply)) {
        return 0;
    }
    mailbox.ack_status = reply[IMG_STATUS_OFFSET];
    if (op == IMG_OP_STATUS && mailbox.ack_status == IMG_OK) {
        mailbox.receiver_phase = reply[IMG_PAYLOAD_OFFSET];
    }
    if ((op == IMG_OP_HISTORY || op == IMG_OP_FW_STATUS) && mailbox.ack_status == IMG_OK) {
        for (unsigned i = 0; i < IMG_PAYLOAD_BYTES; ++i) {
            image[i] = reply[IMG_PAYLOAD_OFFSET + i];
        }
    }
    return 1;
}

static uint32_t receive_reply(uint16_t id, uint16_t position, uint8_t op,
                              uint32_t deadline)
{
    while (before(deadline)) {
        set_packet_layout(2, RX_BYTES);
        RADIO_RXEN = 1;
        if (!wait_event(&RADIO_DISABLED, deadline)) {
            return disable_radio() ? HOST_ACK_TIMEOUT : HOST_RADIO;
        }
        if (RADIO_END != 0 && accept_reply(id, position, op)) {
            if (mailbox.ack_status == IMG_OK) {
                return HOST_OK;
            }
            return HOST_REMOTE;
        }
    }
    return HOST_ACK_TIMEOUT;
}

static void prepare_packet(uint16_t id, uint16_t position, uint8_t op,
                           unsigned data_count, uint32_t crc)
{
    const char *magic = IMG_REQUEST_MAGIC;
    uint8_t *data = request + IMG_PAYLOAD_OFFSET;
    for (unsigned i = 0; i < IMG_MAGIC_BYTES; ++i) {
        request[i] = (uint8_t)magic[i];
    }
    request[IMG_OP_OFFSET] = op;
    request[IMG_STATUS_OFFSET] = 0;
    write_le16(request + IMG_ID_OFFSET, id);
    write_le16(request + IMG_POSITION_OFFSET, position);
    for (unsigned i = 0; i < IMG_PAYLOAD_BYTES; ++i) {
        data[i] = 0;
    }
    if (op == IMG_OP_BEGIN) {
        write_le32(data, crc);
        write_le16(data + 4, IMG_TOTAL_BYTES);
    } else if (op == IMG_OP_RESTORE) {
        write_le16(data, (uint16_t)mailbox.image_size);
        write_le32(data + 2, crc);
    } else if (op == IMG_OP_DATA || op == IMG_OP_FW_DATA) {
        unsigned offset = op == IMG_OP_FW_DATA ? position - mailbox.chunk_offset : position;
        for (unsigned i = 0; i < data_count; ++i) {
            data[i] = image[offset + i];
        }
    } else if (op == IMG_OP_FW_BEGIN) {
        write_le32(data, crc);
        for (unsigned i = 0; i < 16u; ++i) {
            data[4 + i] = image[i];
        }
    } else if (op == IMG_OP_FW_COMMIT) {
        for (unsigned i = 0; i < 16u; ++i) {
            data[i] = image[i];
        }
    }
    write_le16(request + IMG_CRC_OFFSET, frame_crc(request));
}

static void wait_us(uint32_t duration)
{
    uint32_t deadline = now_us() + duration;
    while (before(deadline)) {
    }
}

static uint32_t jitter(void)
{
    jitter_state ^= jitter_state << 13;
    jitter_state ^= jitter_state >> 17;
    jitter_state ^= jitter_state << 5;
    return jitter_state;
}

static uint8_t transmit_attempt(void)
{
    mailbox.ack_status = NO_ACK;
    ++mailbox.attempts;
    return transmit();
}

static uint32_t rendezvous(uint16_t id, uint8_t op, uint32_t crc)
{
    uint32_t started = now_us();
    uint32_t result = HOST_ACK_TIMEOUT;

    prepare_packet(id, 0, op, 0, crc);
    mailbox.last_op = op;
    for (;;) {
        uint32_t next = now_us();
        uint32_t elapsed = next - started;
        uint32_t interval = WAKE_INTERVAL_US + (jitter() & WAKE_INTERVAL_JITTER);

        if (elapsed >= WAKE_TIMEOUT_US - interval) {
            return result;
        }
        next += interval;

        /* Sweep all phases of the CC2510's sleep cycle. Each request has an
           ACK window and a smaller gap than the receiver's live RX dwell. */
        if (!transmit_attempt()) {
            return HOST_RADIO;
        }
        result = receive_reply(id, 0, op, next - WAKE_RADIO_MARGIN_US);
        if (result == HOST_OK) {
            wait_us(CC_RX_SETTLE_US);
            return HOST_OK;
        }
        if (result != HOST_ACK_TIMEOUT &&
            !(result == HOST_REMOTE && mailbox.ack_status == IMG_BUSY)) {
            return result;
        }
        while (before(next)) {
        }
    }
}

static uint32_t exchange(uint16_t id, uint16_t position, uint8_t op,
                         unsigned data_count, uint32_t crc)
{
    uint32_t timeout = ACK_TIMEOUT_CONTROL_US;
    unsigned attempts = PUSH_ATTEMPTS;
    if (op == IMG_OP_DATA || op == IMG_OP_FW_DATA) {
        timeout = ACK_TIMEOUT_DATA_US;
    } else if (op == IMG_OP_FW_COMMIT) {
        /* Authentication and rollback backup precede the ACK.
           The host checks the durable OTA status if reboot hides that ACK. */
        timeout = ACK_TIMEOUT_FW_COMMIT_US;
        attempts = 1;
    }

    prepare_packet(id, position, op, data_count, crc);
    mailbox.last_op = op;
    for (unsigned attempt = 0; attempt < attempts; ++attempt) {
        if (!transmit_attempt()) {
            return HOST_RADIO;
        }
        uint32_t result = receive_reply(id, position, op, now_us() + timeout);
        if (result == HOST_OK) {
            /* CC2510 ACK transmission returns to IDLE and then calibrates RX. */
            wait_us(CC_RX_SETTLE_US);
            return HOST_OK;
        }
        if (result != HOST_ACK_TIMEOUT &&
            !(result == HOST_REMOTE && mailbox.ack_status == IMG_BUSY)) {
            return result;
        }
        if (attempt + 1 == attempts) {
            return result;
        }
        wait_us(4000u + (jitter() & 0x3fffu));
    }
    return HOST_ACK_TIMEOUT;
}

static uint32_t push_image(uint16_t id, uint32_t crc)
{
    uint32_t result = rendezvous(id, IMG_OP_BEGIN, crc);
    for (uint16_t position = 0; result == HOST_OK && position < IMG_TOTAL_BYTES;) {
        unsigned count = IMG_TOTAL_BYTES - position;
        if (count > IMG_PAYLOAD_BYTES) {
            count = IMG_PAYLOAD_BYTES;
        }
        result = exchange(id, position, IMG_OP_DATA, count, 0);
        if (result == HOST_OK) {
            position += count;
            mailbox.progress = position;
        }
    }
    if (result == HOST_OK) {
        result = exchange(id, IMG_TOTAL_BYTES, IMG_OP_COMMIT, 0, 0);
    }
    return result;
}

static uint32_t push_firmware_chunk(uint16_t id)
{
    uint16_t start = (uint16_t)mailbox.chunk_offset;
    uint16_t length = (uint16_t)mailbox.image_size;
    uint32_t result = HOST_OK;
    for (uint16_t sent = 0; result == HOST_OK && sent < length;) {
        unsigned count = length - sent;
        if (count > IMG_PAYLOAD_BYTES) {
            count = IMG_PAYLOAD_BYTES;
        }
        result = exchange(id, start + sent, IMG_OP_FW_DATA, count, 0);
        if (result == HOST_OK) {
            sent += count;
            mailbox.progress = sent;
        }
    }
    return result;
}

static uint32_t run_command(uint32_t command, uint32_t id)
{
    uint32_t result;
    uint8_t op;

    switch (command) {
    case HOST_PUSH:
        op = IMG_OP_BEGIN;
        break;
    case HOST_QUERY:
        op = IMG_OP_STATUS;
        break;
    case HOST_HISTORY:
        op = IMG_OP_HISTORY;
        break;
    case HOST_RESTORE:
        op = IMG_OP_RESTORE;
        break;
    case HOST_FW_BEGIN:
        op = IMG_OP_FW_BEGIN;
        break;
    case HOST_FW_DATA:
        op = IMG_OP_FW_DATA;
        break;
    case HOST_FW_COMMIT:
        op = IMG_OP_FW_COMMIT;
        break;
    case HOST_FW_STATUS:
        op = IMG_OP_FW_STATUS;
        break;
    default:
        return HOST_COMMAND;
    }
    if (id == 0 || id > 0xffffu) {
        return HOST_ARGUMENT;
    }
    uint32_t crc = mailbox.image_crc32;
    if (command == HOST_PUSH) {
        if (mailbox.image_size != IMG_TOTAL_BYTES) {
            return HOST_ARGUMENT;
        }
        if (image_crc32() != crc) {
            return HOST_IMAGE_CRC;
        }
    }
    if (command == HOST_RESTORE && (mailbox.image_size == 0 || mailbox.image_size > 0xffffu)) {
        return HOST_ARGUMENT;
    }
    if (command == HOST_FW_DATA &&
        (mailbox.chunk_offset >= IMG_FW_BYTES || mailbox.image_size == 0 ||
         mailbox.image_size > sizeof(image) || mailbox.image_size > IMG_FW_BYTES - mailbox.chunk_offset)) {
        return HOST_ARGUMENT;
    }

    if (!start_crystal()) {
        CLOCK_HFCLKSTOP = 1;
        return HOST_CLOCK;
    }
    configure_radio();
    jitter_state = (id | 1u) ^ (now_us() << 1);
    if (command == HOST_PUSH) {
        result = push_image((uint16_t)id, crc);
    } else if (command == HOST_FW_DATA) {
        result = push_firmware_chunk((uint16_t)id);
    } else if (command == HOST_FW_COMMIT) {
        result = exchange((uint16_t)id, IMG_FW_BYTES, op, 0, 0);
    } else {
        result = rendezvous((uint16_t)id, op, crc);
    }
    RADIO_POWER = 0;
    CLOCK_HFCLKSTOP = 1;
    return result;
}

static void init_mailbox(void)
{
    mailbox.magic = 0;
    mailbox.command = 0;
    mailbox.state = HOST_BOOT;
    mailbox.transfer_id = 0;
    mailbox.image_size = 0;
    mailbox.image_crc32 = 0;
    mailbox.progress = 0;
    mailbox.attempts = 0;
    mailbox.last_op = 0;
    mailbox.ack_status = NO_ACK;
    mailbox.error = HOST_OK;
    mailbox.receiver_phase = NO_PHASE;
    mailbox.finished_id = 0;
    mailbox.version = HOST_VERSION;
    mailbox.chunk_offset = 0;
    mailbox.features = HOST_FEATURE_OTA;
    mailbox.state = HOST_IDLE;
    barrier();
    mailbox.magic = HOST_MAGIC;
}

void reset(void)
{
    RADIO_POWER = 0;
    start_timer();
    init_mailbox();

    for (;;) {
        uint32_t command = mailbox.command;
        if (command != 0) {
            barrier();
            uint32_t id = mailbox.transfer_id;
            mailbox.state = HOST_BUSY;
            mailbox.progress = 0;
            mailbox.attempts = 0;
            mailbox.last_op = 0;
            mailbox.ack_status = NO_ACK;
            mailbox.error = HOST_OK;
            mailbox.receiver_phase = NO_PHASE;
            mailbox.finished_id = 0;

            uint32_t result = run_command(command, id);
            mailbox.error = result;
            mailbox.finished_id = id;
            barrier();
            mailbox.state = result == HOST_OK ? HOST_DONE : HOST_FAILED;
            barrier();
            mailbox.command = 0;
        }
    }
}
