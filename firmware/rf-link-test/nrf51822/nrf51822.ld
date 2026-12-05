ENTRY(reset)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 256K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 32K
}

/* The small test stays in the first RAM block, also during early startup. */
stack_top = ORIGIN(RAM) + 8K;

SECTIONS
{
    .vectors ORIGIN(FLASH) : { KEEP(*(.vectors)) } > FLASH
    .text : { *(.text .text.*) *(.rodata .rodata.*) } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    .data : { *(.data .data.*) } > RAM AT > FLASH
    .diagnostics ORIGIN(RAM) (NOLOAD) : { KEEP(*(.diagnostics)) } > RAM
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } > RAM
}

ASSERT(SIZEOF(.data) == 0, "No startup initialization for .data")
ASSERT(ADDR(.bss) + SIZEOF(.bss) + 256 <= stack_top, "RAM block too small")
