OUTPUT_FORMAT("elf32-m68k")
ENTRY(start)

MEMORY {
    rom (rx) : ORIGIN = 0, LENGTH = 2M
    ram (rw) : ORIGIN = 0xFFFF0000, LENGTH = 52K /* the last 12 KB are for the stack */
}

SECTIONS {
    .text : { *(.header) *(.text*) *(.rodata*) } > rom
    romEnd = .;

    .bss (NOLOAD) : { bssStart = .; *(.bss*) *(COMMON) . = ALIGN(4); bssEnd = .; } > ram

    .data : { *(.data*) } > rom
    ASSERT(SIZEOF(.data) == 0, "there is no code that copies initialized variables to RAM")

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
