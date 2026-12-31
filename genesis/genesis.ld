OUTPUT_FORMAT("elf32-m68k")
ENTRY(start)

MEMORY {
    rom (rx) : ORIGIN = 0, LENGTH = 2M
    ram (rw) : ORIGIN = 0xFFFF8000, LENGTH = 28K /* the last 4 KB are for the stack */
}

SECTIONS {
    /* everything in here can be reached with 16 bit addresses */
    .near : { *(.header) *(.rodata.near) *(.text*) *(.rodata .rodata.str* .rodata.cst*) } > rom
    ASSERT(SIZEOF(.near) <= 0x8000, "code and small tables must fit in 32 KB")

    .far : { *(.rodata.far) } > rom
    romEnd = .;

    .bss (NOLOAD) : { bssStart = .; *(.bss*) *(COMMON) . = ALIGN(4); bssEnd = .; } > ram

    .data : { *(.data*) } > rom
    ASSERT(SIZEOF(.data) == 0, "there is no code that copies initialized variables to RAM")

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
