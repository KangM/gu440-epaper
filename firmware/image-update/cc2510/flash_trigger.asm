    .module image_flash_trigger
    .globl _flash_start_dma_write
    .globl _flash_start_erase

    ; SWRS055G Figure 22 requires an even address when issuing WRITE in Flash.
    ; Keep this isolated from the compiler's relocatable code.
    .area FLASH_TRIGGER (ABS,CODE)
    .org 0x5ff0
_flash_start_dma_write:
    orl 0xae, #0x02
    ret

    ; Keep the erase opcode on the following even address. TI Figure 25
    ; requires NOP immediately after writing FCTL.ERASE.
_flash_start_erase:
    mov 0xae, #0x01
    nop
    ret
