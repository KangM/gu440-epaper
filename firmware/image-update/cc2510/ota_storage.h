#ifndef GU440_OTA_STORAGE_H
#define GU440_OTA_STORAGE_H

#define OTA_APP_BASE 0x0800u
#define OTA_APP_SIZE 0x5800u
#define OTA_APP_END (OTA_APP_BASE + OTA_APP_SIZE)
#define OTA_APP_PAGE_SIZE 0x0400u
#define OTA_CANDIDATE_BASE 0x0a000UL
#define OTA_ROLLBACK_BASE 0x10000UL
#define OTA_SLOT_SIZE 0x6000u
#define OTA_HEADER_SIZE 0x0800u
#define OTA_RECORD_SIZE 18u
#define OTA_KEY_ADDRESS 0x07f0u

/* NOR records have magic, LE16 transfer ID, LE16 payload length, LE32 CRC,
   then one byte per milestone. Each milestone is written separately. */
#define OTA_CANDIDATE_MAGIC "OTU1"
#define OTA_ROLLBACK_MAGIC "OTB1"
#define OTA_RECORD_ID 4u
#define OTA_RECORD_LENGTH 6u
#define OTA_RECORD_CRC 8u
#define OTA_RECORD_READY 12u
#define OTA_RECORD_TRIAL 13u
#define OTA_RECORD_CONFIRMED 14u
#define OTA_RECORD_ROLLED_BACK 15u
#define OTA_RECORD_INSTALL_STARTED 16u
#define OTA_RECORD_FAILED 17u
#define OTA_MARK_SET 0x00u
#define OTA_MARK_CLEAR 0xffu

#endif
