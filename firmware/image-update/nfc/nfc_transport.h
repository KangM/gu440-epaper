#ifndef IMAGE_UPDATE_NFC_TRANSPORT_H
#define IMAGE_UPDATE_NFC_TRANSPORT_H

#include <stdint.h>

/* Start after hardware.c has initialized Timer 1. All calls are cooperative. */
void nfc_init(void);
/* Start a bounded passive-field sample after the controller wakes. */
void nfc_wake(void);
/* A field sample or a live image session needs the controller clock. */
uint8_t nfc_awake(void);
/* Last confirmed field state since wake, 0 unknown, 1 absent, 2 present. */
uint8_t nfc_field_sample(void);
/* Release the I²C lines and tag VCC drive if the session can sleep. */
uint8_t nfc_prepare_sleep(void);
uint8_t nfc_poll(__xdata uint8_t *request);
uint8_t nfc_reply(const __xdata uint8_t *reply);
uint8_t nfc_reply_pending(void);
/* Layout of the frame the phone is currently using: 52/62 for a full mailbox,
   20/30 for the legacy radio-sized frame. */
uint8_t nfc_payload_bytes(void);
uint8_t nfc_crc_offset(void);
/* Return the tag to its ordinary session before starting a long screen refresh. */
void nfc_pause(void);

#endif
