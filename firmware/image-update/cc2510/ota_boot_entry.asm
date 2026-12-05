    .module ota_boot_entry
    .globl _ota_boot_install
    .globl _ota_boot_write
    .globl _ota_boot_erase

    .area OTA_ENTRY (ABS,CODE)
    .org 0x0000
    ljmp 0x0090
    .org 0x0090
    mov sp, #0x6f
    lcall _ota_boot_install
    ljmp 0x0800

    ; The application page containing the regular flash triggers is erased
    ; during installation. These opcodes run from the protected boot region.
    .org 0x009a
_ota_boot_write:
    ; FCTL is a command register. A read-modify-write can retain ERASE.
    mov 0xae, #0x02
    ret
_ota_boot_erase:
    mov 0xae, #0x01
    nop
    ret
