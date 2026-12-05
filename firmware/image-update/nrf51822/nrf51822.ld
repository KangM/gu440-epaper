ENTRY(reset)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 256K
    RAM (rwx)   : ORIGIN = 0x20000000, LENGTH = 8K
}

/* All state fits in the first always-on RAM block. */
stack_top = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .vectors ORIGIN(FLASH) : { KEEP(*(.vectors)) } > FLASH
    .text : { *(.text .text.*) *(.rodata .rodata.*) } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    .mailbox ORIGIN(RAM) (NOLOAD) : { KEEP(*(.mailbox)) } > RAM
    .host_image (ORIGIN(RAM) + 0x100) (NOLOAD) : { KEEP(*(.host_image)) } > RAM
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } > RAM
    .data : { *(.data .data.*) } > RAM AT > FLASH
}

ASSERT(SIZEOF(.mailbox) == 64, "Unexpected mailbox size")
ASSERT(SIZEOF(.host_image) == 5512, "Unexpected image buffer size")
ASSERT(SIZEOF(.data) == 0, "No startup initialization for .data")
ASSERT(ADDR(.bss) + SIZEOF(.bss) + 512 <= stack_top, "No stack space")
