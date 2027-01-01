| Vectors, cartridge header and startup code

    .section .header, "ax"
    .long 0x01000000, start             | stack pointer, entry point
    .rept 28
    .long halt
    .endr
    .long verticalBlank                 | interrupt level 6
    .rept 33
    .long halt
    .endr

    .ascii "SEGA MEGA DRIVE "
    .ascii "(C)2026         "
    .ascii "AUTOGRAMS                                       "
    .ascii "AUTOGRAMS                                       "
    .ascii "GM 00000000-00"
    .word 0                             | checksum, not used
    .ascii "J               "
    .long 0, romEnd - 1, 0xFF0000, 0xFFFFFF
    .ascii "RA"                         | battery backed RAM, for numerals and benchmarks
    .word 0xF820
    .long 0x200001, 0x203FFF
    .ascii "            "
    .ascii "                                        "
    .ascii "JUE             "

    .text
    .global start
start:
    move.w #0x2700, %sr

    move.b 0xA10001, %d0                | newer consoles need to be shown who made this
    and.b #15, %d0
    beq.s 1f
    move.l #0x53454741, 0xA14000        | SEGA
1:
    lea bssStart, %a0
    lea bssEnd, %a1
    bra.s 3f
2:  clr.l (%a0)+
3:  cmpa.l %a1, %a0
    blo.s 2b

    jsr main
halt:
    bra.s halt

verticalBlank:
    movem.l %d0-%d1/%a0-%a1, -(%sp)
    jsr onFrame
    movem.l (%sp)+, %d0-%d1/%a0-%a1
    rte
