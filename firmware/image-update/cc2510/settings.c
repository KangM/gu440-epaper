#include "hardware.h"
#include "led.h"
#include "settings.h"
#include "spi_flash.h"

/* The external NOR is 128 KiB. Slots 0..4 hold the staging image and the four
   history entries at 8 KiB each, so 0xA000 is the first sector nobody owns. */
#define SETTINGS_ADDRESS 0xa000u
#define SETTINGS_BYTES 16u
#define PERIOD_MIN 2u
#define PERIOD_MAX 100u
#define RECORD_CRC_BYTES 10u

static const __code uint8_t settings_magic[4] = {'L', 'G', 'T', '1'};

__xdata struct light_settings light;

static uint16_t record_crc(const __xdata uint8_t *bytes, uint8_t length)
{
    uint16_t crc = 0xffffu;
    uint8_t i;
    uint8_t bit;

    for (i = 0; i < length; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) :
                                   (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void defaults(void)
{
    light.flags = IMG_LIGHT_ON | IMG_LIGHT_RING | IMG_LIGHT_WHITE;
    light.brightness = 100;
    light.red = 100;
    light.green = 100;
    light.blue = 100;
    light.period = 2;
}

/* A wiped or half-written sector must not leave the tag with no light at all,
   so every field is range checked instead of trusted. */
static uint8_t valid(void)
{
    return (uint8_t)((light.flags & (uint8_t)~(IMG_LIGHT_ON | IMG_LIGHT_RING | IMG_LIGHT_WHITE)) == 0u &&
                     light.brightness <= 100u && light.red <= 100u &&
                     light.green <= 100u && light.blue <= 100u &&
                     light.period >= PERIOD_MIN && light.period <= PERIOD_MAX);
}

static void clamp(void)
{
    if (light.flags & (uint8_t)~(IMG_LIGHT_ON | IMG_LIGHT_RING | IMG_LIGHT_WHITE)) {
        light.flags &= (uint8_t)(IMG_LIGHT_ON | IMG_LIGHT_RING | IMG_LIGHT_WHITE);
    }
    if (light.brightness > 100u) {
        light.brightness = 100u;
    }
    if (light.red > 100u) {
        light.red = 100u;
    }
    if (light.green > 100u) {
        light.green = 100u;
    }
    if (light.blue > 100u) {
        light.blue = 100u;
    }
    if (light.period < PERIOD_MIN) {
        light.period = PERIOD_MIN;
    } else if (light.period > PERIOD_MAX) {
        light.period = PERIOD_MAX;
    }
}

void settings_init(void)
{
    __xdata uint8_t record[SETTINGS_BYTES];
    uint8_t stored = 0;

    defaults();
    if (!spi_flash_open()) {
        return;
    }
    if (spi_flash_read(SETTINGS_ADDRESS, record, SETTINGS_BYTES)) {
        stored = (uint8_t)(record[0] == settings_magic[0] &&
                           record[1] == settings_magic[1] &&
                           record[2] == settings_magic[2] &&
                           record[3] == settings_magic[3] &&
                           record_crc(record, RECORD_CRC_BYTES) ==
                               ((uint16_t)record[10] | ((uint16_t)record[11] << 8)));
    }
    spi_flash_close();
    if (!stored) {
        return;
    }
    light.flags = record[4];
    light.brightness = record[5];
    light.red = record[6];
    light.green = record[7];
    light.blue = record[8];
    light.period = record[9];
    if (!valid()) {
        defaults();
    }
}

static uint8_t persist(void)
{
    __xdata uint8_t record[SETTINGS_BYTES];
    uint16_t crc;
    uint8_t i;
    uint8_t ok;

    for (i = 0; i < 4u; ++i) {
        record[i] = settings_magic[i];
    }
    record[4] = light.flags;
    record[5] = light.brightness;
    record[6] = light.red;
    record[7] = light.green;
    record[8] = light.blue;
    record[9] = light.period;
    crc = record_crc(record, RECORD_CRC_BYTES);
    record[10] = (uint8_t)crc;
    record[11] = (uint8_t)(crc >> 8);
    for (i = 12u; i < SETTINGS_BYTES; ++i) {
        record[i] = 0xffu;
    }

    if (!spi_flash_open()) {
        return 0;
    }
    ok = spi_flash_erase_sector(SETTINGS_ADDRESS) &&
         spi_flash_program(SETTINGS_ADDRESS, record, SETTINGS_BYTES);
    spi_flash_close();
    return ok;
}

uint8_t settings_apply(const __xdata uint8_t *payload)
{
    light.flags = payload[0];
    light.brightness = payload[1];
    light.red = payload[2];
    light.green = payload[3];
    light.blue = payload[4];
    light.period = payload[5];
    clamp();
    led_settings_changed();
    return persist();
}

void settings_dump(__xdata uint8_t *payload)
{
    payload[0] = light.flags;
    payload[1] = light.brightness;
    payload[2] = light.red;
    payload[3] = light.green;
    payload[4] = light.blue;
    payload[5] = light.period;
    payload[6] = 0;
    payload[7] = 0;
}
