    .module image_boot_vectors

    ; The first two pages belong to the bootloader. Until OTA installation
    ; is implemented, reset starts the application directly.
    .area BOOT_VECTORS (ABS,CODE)
    .org 0x0000
    ljmp 0x0800

    ; CC2510 interrupt vector offsets are preserved in the application.
    .org 0x0003
    ljmp 0x0803
    .org 0x000b
    ljmp 0x080b
    .org 0x0013
    ljmp 0x0813
    .org 0x001b
    ljmp 0x081b
    .org 0x0023
    ljmp 0x0823
    .org 0x002b
    ljmp 0x082b
    .org 0x0033
    ljmp 0x0833
    .org 0x003b
    ljmp 0x083b
    .org 0x0043
    ljmp 0x0843
    .org 0x004b
    ljmp 0x084b
    .org 0x0053
    ljmp 0x0853
    .org 0x005b
    ljmp 0x085b
    .org 0x0063
    ljmp 0x0863
    .org 0x006b
    ljmp 0x086b
    .org 0x0073
    ljmp 0x0873
    .org 0x007b
    ljmp 0x087b
    .org 0x0083
    ljmp 0x0883
    .org 0x008b
    ljmp 0x088b
