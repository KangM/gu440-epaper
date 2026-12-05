#include "ota_auth.h"
#include "ota_storage.h"
#include "spi_flash.h"

/* TI SWRS055G §12.12 and SWRA172C §3.2, NIST SP 800-38B. */
__sfr __at (0xb1) AUTH_ENCDI;
__sfr __at (0xb2) AUTH_ENCDO;
__sfr __at (0xb3) AUTH_ENCCS;

#define AES_LOAD_KEY 0x05u
#define AES_ENCRYPT_ECB 0x41u
#define AES_READY 0x08u
#define AES_BYTES 16u
#define CANDIDATE_PAYLOAD (OTA_CANDIDATE_BASE + OTA_HEADER_SIZE)
#define READ_BYTES 128u
#if OTA_APP_SIZE % READ_BYTES || READ_BYTES % AES_BYTES
#error OTA authentication requires complete AES blocks and aligned NOR reads
#endif

static const __code uint8_t begin_domain[8] = {'G', '4', '4', '0', 'B', 'E', 'G', '1'};
static const __code uint8_t image_domain[8] = {'G', '4', '4', '0', 'I', 'M', 'G', '1'};
static __xdata uint8_t block_window[READ_BYTES];
static __xdata uint8_t chain[AES_BYTES];
static __xdata uint8_t subkey[AES_BYTES];

static uint8_t aes_ready(void)
{
    uint8_t attempts = 0;

    do {
        if (AUTH_ENCCS & AES_READY) {
            return 1;
        }
    } while (++attempts);
    return 0;
}

static uint8_t encrypt_chain(const __xdata uint8_t *block, uint8_t final)
{
    uint8_t i;

    if (final) {
        for (i = 0; i < AES_BYTES; ++i) {
            chain[i] ^= subkey[i];
        }
    }
    AUTH_ENCCS = AES_ENCRYPT_ECB;
    for (i = 0; i < AES_BYTES; ++i) {
        AUTH_ENCDI = chain[i] ^ block[i];
    }
    /* TI's CPU-driven sequence waits at least 40 NOPs before reading ENCDO. */
    for (i = 0; i < 40u; ++i) {
        __asm
            nop
        __endasm;
    }
    for (i = 0; i < AES_BYTES; ++i) {
        chain[i] = AUTH_ENCDO;
    }
    return aes_ready();
}

static uint8_t begin_mac(const __code uint8_t *domain, uint16_t id, uint32_t crc)
{
    const __code uint8_t *key = (const __code uint8_t *)OTA_KEY_ADDRESS;
    uint8_t not_erased = 0;
    uint8_t carry = 0;
    uint8_t i;

    AUTH_ENCCS = AES_LOAD_KEY;
    for (i = 0; i < AES_BYTES; ++i) {
        uint8_t byte = key[i];
        AUTH_ENCDI = byte;
        not_erased |= (uint8_t)~byte;
        chain[i] = block_window[i] = 0;
    }
    if (!aes_ready() || !not_erased || !encrypt_chain(block_window, 0)) {
        return 0;
    }
    /* K1 = AES(key, 0) doubled in GF(2^128), in big-endian byte order. */
    for (i = AES_BYTES; i; --i) {
        uint8_t byte = chain[i - 1u];
        subkey[i - 1u] = (uint8_t)((byte << 1) | carry);
        carry = byte >> 7;
        chain[i - 1u] = 0;
    }
    if (carry) {
        subkey[AES_BYTES - 1u] ^= 0x87u;
    }
    for (i = 0; i < 8u; ++i) {
        block_window[i] = domain[i];
    }
    block_window[8] = (uint8_t)id;
    block_window[9] = (uint8_t)(id >> 8);
    block_window[12] = (uint8_t)crc;
    block_window[13] = (uint8_t)(crc >> 8);
    block_window[14] = (uint8_t)(crc >> 16);
    block_window[15] = (uint8_t)(crc >> 24);
    return 1;
}

static uint8_t matches_tag(const __xdata uint8_t *tag)
{
    uint8_t difference = 0;
    uint8_t i;

    for (i = 0; i < AES_BYTES; ++i) {
        difference |= chain[i] ^ tag[i];
    }
    return difference == 0;
}

uint8_t ota_authorize_begin(uint16_t id, uint32_t crc, const __xdata uint8_t *tag)
{
    return begin_mac(begin_domain, id, crc) && encrypt_chain(block_window, 1) && matches_tag(tag);
}

uint8_t ota_authorize_image(uint16_t id, uint32_t crc, const __xdata uint8_t *tag)
{
    uint16_t offset;
    uint8_t i;

    if (!begin_mac(image_domain, id, crc) || !encrypt_chain(block_window, 0)) {
        return 0;
    }
    for (offset = 0; offset < OTA_APP_SIZE; offset += READ_BYTES) {
        if (!spi_flash_read(CANDIDATE_PAYLOAD + offset, block_window, READ_BYTES)) {
            return 0;
        }
        for (i = 0; i < READ_BYTES; i += AES_BYTES) {
            uint8_t final = offset + i == OTA_APP_SIZE - AES_BYTES;
            if (!encrypt_chain(block_window + i, final)) {
                return 0;
            }
        }
    }
    return matches_tag(tag);
}
