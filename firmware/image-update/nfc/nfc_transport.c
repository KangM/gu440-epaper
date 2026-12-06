#include "nfc_transport.h"
#include "../image_protocol.h"
#include "../cc2510/hardware.h"

/* Same SDA, SCL and tag-power settings as the working I²C read probe. */
__sfr __at (0x8f) NFC_P0INP;
__sfr __at (0xf3) NFC_P0SEL;
__sfr __at (0xf4) NFC_P1SEL;
__sfr __at (0xfd) NFC_P0DIR;
__sfr __at (0xfe) NFC_P1DIR;
__sbit __at (0x84) NFC_SDA;
__sbit __at (0x86) NFC_SCL;
__sbit __at (0x90) NFC_POWER;

#define SDA_MASK 0x10u
#define SCL_MASK 0x40u
#define POWER_MASK 0x01u
#define BUS_MASK (SDA_MASK | SCL_MASK)
#define ADDR_WRITE 0xaau
#define ADDR_READ 0xabu
#define BLOCK_SESSION 0xfeu
#define BLOCK_SRAM 0xf8u
#define BLOCK_BYTES 16u
#define SRAM_BYTES 64u
#define SRAM_BLOCKS (SRAM_BYTES / BLOCK_BYTES)

#define REG_NC 0u
#define REG_NS 6u
#define NC_PASS 0x40u
#define NC_MIRROR 0x02u
#define NC_RECEIVE 0x01u
#define NS_I2C_READY 0x10u
#define NS_RF_READY 0x08u
#define NS_FIELD 0x01u

#define HALF_TICKS 2u
#define READ_GAP_TICKS 16u
#define STOP_BUDGET_TICKS 64u
#define I2C_BUDGET_TICKS 1829u /* Bound a complete block transaction to about 9 ms. */
#define IDLE_POLL_TICKS 1625u /* 8 ms at 26 MHz / 128. */
#define ACTIVE_POLL_TICKS 406u
#define POWER_SETTLE_TICKS 407u  /* 2 ms */
#define POWER_SAMPLE_RETRY_TICKS 813u
#define POWER_SAMPLE_LIMIT_TICKS 3250u  /* 16 ms before the last attempt expires. */
#define INACTIVITY_TICKS 304688UL /* 1.5 s without a request or response. */

enum {
    IDLE,
    CHECK_IDLE_MODE,
    MODE_OFF,
    MODE_DIRECTION,
    MODE_ON,
    CHECK_MODE,
    WAIT_REQUEST,
    READ_BLOCK,
    CHECK_REQUEST,
    WAIT_HANDLER,
    WRITE_BLOCK,
    WAIT_READER,
    RESTORE_MODE,
    RESTORE_DIRECTION,
    WAIT_REMOVAL
};

static __xdata uint8_t mailbox[SRAM_BYTES];
static __xdata uint8_t register_value;
static uint8_t state;
/* Frame width the phone is using: 64 bytes when it fills the mailbox, 32 when
   it speaks the legacy radio-sized frame with a zero-filled tail. */
static uint8_t frame_bytes = IMG_FRAME_BYTES;
static uint8_t direction;
static uint8_t idle_direction;
static uint8_t owns_session;
static uint8_t block_index;
static uint8_t powered;
static uint8_t sample_pending;
static uint8_t last_field;
static uint16_t bus_start_tick;
static uint16_t bus_budget_ticks;
static uint16_t last_tick;
static uint32_t ticks;
static uint32_t last_query;
static uint32_t last_progress;
static uint32_t power_started;

static void release_bus(void)
{
    NFC_P0DIR &= (uint8_t)~BUS_MASK;
}

static void wait_half(void)
{
    delay_ticks(HALF_TICKS);
}

static uint8_t clock_high(void)
{
    NFC_P0DIR &= (uint8_t)~SCL_MASK;
    do {
        if ((uint16_t)(timer_ticks() - bus_start_tick) >= bus_budget_ticks) {
            return 0;
        }
    } while (!NFC_SCL);
    wait_half();
    return 1;
}

static uint8_t bus_start(void)
{
    NFC_P0DIR &= (uint8_t)~SDA_MASK;
    if (!clock_high() || !NFC_SDA) {
        return 0;
    }
    NFC_P0DIR |= SDA_MASK;
    wait_half();
    NFC_P0DIR |= SCL_MASK;
    return 1;
}

static uint8_t bus_stop(void)
{
    uint8_t clock_released;
    NFC_P0DIR |= BUS_MASK;
    wait_half();
    clock_released = clock_high();
    release_bus();
    wait_half();
    return clock_released && NFC_SDA;
}

static uint8_t abort_bus(void)
{
    /* Give STOP its own small budget after a failed transaction. Both pins
       are released even if the tag still holds the clock low. */
    bus_start_tick = timer_ticks();
    bus_budget_ticks = STOP_BUDGET_TICKS;
    bus_stop();
    return 0;
}

static uint8_t write_byte(uint8_t value)
{
    uint8_t mask;
    uint8_t ack;
    for (mask = 0x80u; mask; mask >>= 1) {
        if (value & mask) {
            NFC_P0DIR &= (uint8_t)~SDA_MASK;
        } else {
            NFC_P0DIR |= SDA_MASK;
        }
        wait_half();
        if (!clock_high()) {
            return 0;
        }
        NFC_P0DIR |= SCL_MASK;
    }
    NFC_P0DIR &= (uint8_t)~SDA_MASK;
    wait_half();
    if (!clock_high()) {
        return 0;
    }
    ack = !NFC_SDA;
    NFC_P0DIR |= SCL_MASK;
    return ack;
}

static uint8_t read_byte(__xdata uint8_t *output)
{
    uint8_t bit;
    uint8_t value = 0;
    NFC_P0DIR &= (uint8_t)~SDA_MASK;
    for (bit = 0; bit < 8u; ++bit) {
        wait_half();
        if (!clock_high()) {
            return 0;
        }
        value = (value << 1) | (uint8_t)NFC_SDA;
        NFC_P0DIR |= SCL_MASK;
    }
    /* Rev. 3.6, Fig. 18/19: ACK the last byte as well, then STOP. */
    NFC_P0DIR |= SDA_MASK;
    wait_half();
    if (!clock_high()) {
        return 0;
    }
    NFC_P0DIR |= SCL_MASK;
    *output = value;
    return 1;
}

static uint8_t begin_write(uint8_t address)
{
    bus_start_tick = timer_ticks();
    bus_budget_ticks = I2C_BUDGET_TICKS;
    return bus_start() && write_byte(ADDR_WRITE) && write_byte(address);
}

static uint8_t read_tag(uint8_t address, uint8_t reg,
                        __xdata uint8_t *output, uint8_t count)
{
    uint8_t i;
    if (!begin_write(address) ||
        (address == BLOCK_SESSION && !write_byte(reg)) || !bus_stop()) {
        return abort_bus();
    }
    /* The two transactions form one atomic register/block read. Repeated
       START has a separate reset function on this chip. */
    delay_ticks(READ_GAP_TICKS);
    if (!bus_start() || !write_byte(ADDR_READ)) {
        return abort_bus();
    }
    for (i = 0; i < count; ++i) {
        if (!read_byte(output + i)) {
            return abort_bus();
        }
    }
    return bus_stop() ? 1u : abort_bus();
}

static uint8_t read_register(uint8_t reg)
{
    return read_tag(BLOCK_SESSION, reg, &register_value, 1u);
}

static uint8_t read_field_status(void)
{
    if (!read_register(REG_NS)) {
        return 0;
    }
    last_field = (register_value & NS_FIELD) ? 2u : 1u;
    return 1;
}

static uint8_t write_mode(uint8_t mask, uint8_t value)
{
    /* Session block FE only. Never write persistent EEPROM/configuration. */
    if (!begin_write(BLOCK_SESSION) || !write_byte(REG_NC) ||
        !write_byte(mask) || !write_byte(value)) {
        return abort_bus();
    }
    return bus_stop() ? 1u : abort_bus();
}

static uint8_t write_sram(uint8_t index)
{
    uint8_t i;
    const __xdata uint8_t *block = mailbox + index * BLOCK_BYTES;
    if (!begin_write(BLOCK_SRAM + index)) {
        return abort_bus();
    }
    for (i = 0; i < BLOCK_BYTES; ++i) {
        if (!write_byte(block[i])) {
            return abort_bus();
        }
    }
    return bus_stop() ? 1u : abort_bus();
}

static uint8_t valid_frame(const __xdata uint8_t *data, const char *magic, uint8_t crc_offset)
{
    uint8_t i;
    uint8_t bit;
    uint16_t crc = 0xffffu;
    for (i = 0; i < IMG_MAGIC_BYTES; ++i) {
        if (data[i] != (uint8_t)magic[i]) {
            return 0;
        }
    }
    for (i = 0; i < crc_offset; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (bit = 0; bit < 8u; ++bit) {
            crc = (crc & 0x8000u) ? (crc << 1) ^ 0x1021u : crc << 1;
        }
    }
    return data[crc_offset] == (uint8_t)crc &&
           data[crc_offset + 1u] == (uint8_t)(crc >> 8);
}

uint8_t nfc_payload_bytes(void)
{
    return (uint8_t)(frame_bytes - (IMG_PAYLOAD_OFFSET + 2u));
}

uint8_t nfc_crc_offset(void)
{
    return (uint8_t)(frame_bytes - 2u);
}

void nfc_init(void)
{
    NFC_P0SEL &= (uint8_t)~BUS_MASK;
    release_bus();
    NFC_SDA = 0;
    NFC_SCL = 0;
    NFC_P0INP |= BUS_MASK;
    NFC_P1SEL &= (uint8_t)~POWER_MASK;
    state = IDLE;
    owns_session = 0;
    powered = 0;
    ticks = 0;
    last_query = 0;
    last_progress = 0;
    nfc_wake();
}

void nfc_wake(void)
{
    if (powered) {
        return;
    }
    release_bus();
    NFC_POWER = 1;
    NFC_P1DIR |= POWER_MASK;
    powered = 1;
    sample_pending = 1;
    last_field = 0;

    /* Timer 1 may have stopped or restarted while the controller slept. */
    last_tick = timer_ticks();
    power_started = ticks;
    last_query = ticks - POWER_SAMPLE_RETRY_TICKS;
}

uint8_t nfc_awake(void)
{
    return powered && (sample_pending || owns_session ||
                       (state != IDLE && state != WAIT_REMOVAL));
}

uint8_t nfc_field_sample(void)
{
    return last_field;
}

uint8_t nfc_prepare_sleep(void)
{
    if (nfc_awake()) {
        return 0;
    }
    if (powered) {
        release_bus();
        /* Release the VCC drive so the RF field can still power the tag. */
        NFC_P1DIR &= (uint8_t)~POWER_MASK;
        powered = 0;
        /* A new powered sample can admit a phone re-tapped during sleep. */
        state = IDLE;
    }
    return 1;
}

void nfc_pause(void)
{
    /* Do not touch an unknown session owned by a different firmware. */
    if (owns_session) {
        write_mode(NC_PASS, 0);
        write_mode(NC_RECEIVE, idle_direction);
    }
    owns_session = 0;
    state = WAIT_REMOVAL;
}

uint8_t nfc_reply_pending(void)
{
    return state == WAIT_HANDLER || state == WRITE_BLOCK ||
           state == WAIT_READER ||
           (!direction && state >= MODE_OFF && state <= CHECK_MODE);
}

uint8_t nfc_reply(const __xdata uint8_t *reply)
{
    uint8_t i;
    if (state != WAIT_HANDLER || !valid_frame(reply, IMG_REPLY_MAGIC, nfc_crc_offset())) {
        return 0;
    }
    for (i = 0; i < frame_bytes; ++i) {
        mailbox[i] = reply[i];
    }
    for (; i < SRAM_BYTES; ++i) {
        mailbox[i] = 0;
    }
    /* NXP AN11579 §4.1: turn off before switching TRANSFER_DIR. */
    direction = 0;
    state = MODE_OFF;
    return 1;
}

uint8_t nfc_poll(__xdata uint8_t *request)
{
    uint8_t i;
    uint16_t now;
    if (!powered) {
        return 0;
    }
    now = timer_ticks();
    ticks += (uint16_t)(now - last_tick);
    last_tick = now;

    if (sample_pending) {
        if (ticks - power_started < POWER_SETTLE_TICKS ||
            ticks - last_query < POWER_SAMPLE_RETRY_TICKS) {
            return 0;
        }
        last_query = ticks;
        if (read_field_status()) {
            sample_pending = 0;
            if (!(register_value & NS_FIELD)) {
                state = IDLE;
            } else if (state == IDLE) {
                state = CHECK_IDLE_MODE;
            }
        } else if (ticks - power_started >= POWER_SAMPLE_LIMIT_TICKS) {
            sample_pending = 0;
        }
        return 0;
    }

    if (owns_session && state != RESTORE_DIRECTION && ticks - last_progress >= INACTIVITY_TICKS) {
        state = RESTORE_MODE;
    }

    switch (state) {
    case IDLE:
    case WAIT_REMOVAL:
        if (ticks - last_query < IDLE_POLL_TICKS) {
            break;
        }
        last_query = ticks;
        if (read_field_status()) {
            if (!(register_value & NS_FIELD)) {
                state = IDLE;
            } else if (state == IDLE) {
                state = CHECK_IDLE_MODE;
            }
        }
        break;
    case CHECK_IDLE_MODE:
        /* Mirror mode aliases EEPROM and inherits its locks. Leave that and
           any unexpected existing pass-through configuration untouched. */
        if (!read_register(REG_NC) || (register_value & (NC_PASS | NC_MIRROR))) {
            state = WAIT_REMOVAL;
            break;
        }
        idle_direction = register_value & NC_RECEIVE;
        owns_session = 1;
        last_progress = ticks;
        direction = NC_RECEIVE;
        state = MODE_DIRECTION;
        break;
    case MODE_OFF:
        state = write_mode(NC_PASS, 0) ? MODE_DIRECTION : RESTORE_MODE;
        break;
    case MODE_DIRECTION:
        state = write_mode(NC_RECEIVE, direction) ? MODE_ON : RESTORE_MODE;
        break;
    case MODE_ON:
        state = write_mode(NC_PASS, NC_PASS) ? CHECK_MODE : RESTORE_MODE;
        break;
    case CHECK_MODE:
        if (read_register(REG_NC) &&
            (register_value & (NC_PASS | NC_RECEIVE | NC_MIRROR)) == (NC_PASS | direction)) {
            state = direction ? WAIT_REQUEST : WRITE_BLOCK;
            block_index = 0;
        } else {
            state = RESTORE_MODE;
        }
        break;
    case WAIT_REQUEST:
    case WAIT_READER:
        if (ticks - last_query < ACTIVE_POLL_TICKS) {
            break;
        }
        last_query = ticks;
        if (!read_field_status() || !(register_value & NS_FIELD)) {
            state = RESTORE_MODE;
        } else if (state == WAIT_REQUEST && (register_value & NS_I2C_READY)) {
            block_index = 0;
            state = READ_BLOCK;
        } else if (state == WAIT_READER && !(register_value & NS_RF_READY)) {
            last_progress = ticks;
            direction = NC_RECEIVE;
            state = MODE_OFF;
        }
        break;
    case READ_BLOCK:
        if (!read_tag(BLOCK_SRAM + block_index, 0,
                      mailbox + block_index * BLOCK_BYTES, BLOCK_BYTES)) {
            state = RESTORE_MODE;
        } else if (++block_index == SRAM_BLOCKS) {
            /* Read the terminator block FB last to release the I²C lock. */
            state = CHECK_REQUEST;
        }
        break;
    case CHECK_REQUEST:
        if (!read_field_status() || !(register_value & NS_FIELD)) {
            state = RESTORE_MODE;
            break;
        }
        state = WAIT_REQUEST;
        if (mailbox[IMG_STATUS_OFFSET]) {
            break;
        }
        if (valid_frame(mailbox, IMG_REQUEST_MAGIC, NFC_FRAME_BYTES - 2u)) {
            frame_bytes = NFC_FRAME_BYTES;
        } else if (valid_frame(mailbox, IMG_REQUEST_MAGIC, IMG_CRC_OFFSET)) {
            /* Legacy frame: the phone zero fills the rest of the mailbox. */
            for (i = IMG_FRAME_BYTES; i < SRAM_BYTES; ++i) {
                if (mailbox[i]) {
                    return 0;
                }
            }
            frame_bytes = IMG_FRAME_BYTES;
        } else {
            break;
        }
        for (i = 0; i < frame_bytes; ++i) {
            request[i] = mailbox[i];
        }
        last_progress = ticks;
        state = WAIT_HANDLER;
        return 1;
    case WRITE_BLOCK:
        if (!write_sram(block_index)) {
            state = RESTORE_MODE;
        } else if (++block_index == SRAM_BLOCKS) {
            /* Writing FB creates SRAM_RF_READY for the phone. */
            state = WAIT_READER;
        }
        break;
    case RESTORE_MODE:
        if (write_mode(NC_PASS, 0)) {
            state = RESTORE_DIRECTION;
        } else {
            /* PTHRU is also automatically reset on field loss. */
            state = WAIT_REMOVAL;
            owns_session = 0;
        }
        break;
    case RESTORE_DIRECTION:
        write_mode(NC_RECEIVE, idle_direction);
        owns_session = 0;
        state = WAIT_REMOVAL;
        break;
    case WAIT_HANDLER:
        break;
    }
    return 0;
}
