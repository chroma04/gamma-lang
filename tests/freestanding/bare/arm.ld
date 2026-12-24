/* The Arm MPS2-AN386 board: code and data in the 4 MiB of SSRAM at address 0 (where the vector
 * table must be), the stack at the top of the RAM at 0x20000000. */
ENTRY(gm_bare_reset)
SECTIONS {
    . = 0x00000000;
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) }
    .ARM.exidx : { *(.ARM.exidx*) }
    .data : { *(.data*) }
    .bss : { __bss_start = .; *(.bss*) *(COMMON) __bss_end = .; }
    __stack_top = 0x20400000;
}
