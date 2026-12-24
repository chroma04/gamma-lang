/* The RISC-V `virt` board, 32-bit or 64-bit: everything in its RAM at 0x80000000, where it starts without a BIOS,
 * and a stack of 256 KiB after the program. */
ENTRY(_start)
SECTIONS {
    . = 0x80000000;
    .text : { KEEP(*(.text.start)) *(.text*) }
    .rodata : { *(.rodata*) *(.srodata*) }
    .data : { *(.data*) *(.sdata*) }
    .bss : { __bss_start = .; *(.sbss*) *(.bss*) *(COMMON) __bss_end = .; }
    . = ALIGN(16) + 0x40000;
    __stack_top = .;
}
