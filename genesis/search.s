| The search. Goes through the counts of all letters depth first; every depth has its own copy of the code.
|
| d0  hash after choosing a count      a0  first table for this depth, its middle
| d1  what is added to every delta     a1  next delta for this depth
| d3  low half of the hash             a2  second table for this depth, its middle
|                                      a5  where to continue after everything deeper was searched
|
| Trying a count is what takes most of the time, so there is no loop: the code that does it is repeated
| once for every count that is left to try. `try_5_12` tries a count at depth 5 when there are 12 left.
| `starts_*` knows where to jump in.
|
| The numbers on the right are clock cycles.

    .include "tables.s"

    .bss
    .balign 4
    .global used
used:   .space 17 * 16      | how many times each letter was used so far, for every depth

    .altmacro

    .macro LOAD_TABLES depth
    lea table_\depth + 0x8000, %a0      | 12
    lea table_\depth + 0x18000, %a2     | 12
    .endm

    .macro TRY depth, left
try_\depth\()_\left:
    move.l (%a1)+, %d0                  | 12
    add.l %d1, %d0                      | 8
    move.w %d0, %d3                     | 4
    swap %d0                            | 4
    btst %d0, (%a0, %d3.w)              | 14
    bne.s hit_\depth\()_\left           | 8
    .endm

    .macro HIT depth, left, next
hit_\depth\()_\left:
    btst %d3, (%a2, %d0.w)              | 14
    beq.s try_\depth\()_\next           | 10
    lea try_\depth\()_\next(%pc), %a5
    bra.w survive_\depth
    .endm

    .macro SKIP depth, left
    bra.s try_\depth\()_\left           | 10
    .endm

    | Groups of 8 are as far as short branches can reach
    .macro TRY_ALL depth
    .set left, tries_\depth
    .rept (tries_\depth + 7) / 8
    .set size, 8
    .if left < 8
    .set size, left
    .endif

    .set index, 0
    .rept size
    TRY \depth, %(left - index)
    .set index, index + 1
    .endr

    SKIP \depth, %(left - size)

    .set index, 0
    .rept size
    HIT \depth, %(left - index), %(left - index - 1)
    .set index, index + 1
    .endr

    .set left, left - size
    .endr
    .endm

    .macro LEVEL depth, previous, next
level_\depth:
    .if \depth == 0
    LOAD_TABLES \depth
    .else
    .if table_\depth - table_\previous
    LOAD_TABLES \depth
    .endif
    .endif

    moveq #0, %d2                       | 4
    move.b (used + 17 * \depth).w, %d2  | 12
    lsl.w #3, %d2                       | 12
    lea (starts_\depth).w, %a3          | 8
    adda.w %d2, %a3                     | 8
    move.l (%a3)+, %d1                  | 12
    add.l %d0, %d1                      | 8
    movea.w (%a3)+, %a4                 | 8
    movea.w (%a3), %a1                  | 8
    jmp (%a4)                           | 8

    TRY_ALL \depth

try_\depth\()_0:
    .if \depth == 0
    bra finish
    .else
    movem.l (%sp)+, %d1/%a1/%a5         | 36
    .if table_\depth - table_\previous
    LOAD_TABLES \previous
    .endif
    jmp (%a5)                           | 8
    .endif

survive_\depth:
    swap %d0                            | 4
    movem.l %d1/%a1/%a5, -(%sp)         | 32

    | Add the letters of the numeral, 4 at a time; only letters without a count matter from here on.
    | They are stored after the deltas, at the same distance for every numeral.
    .set offset, (\depth + 1) / 4 * 4
    .set distance, 4 * numeralCount - 4
    .rept 4 - (\depth + 1) / 4
    move.l distance(%a1), %d4                           | 16
    add.l (used + 16 * \depth + offset).w, %d4          | 18
    move.l %d4, (used + 16 * \next + offset).w          | 16
    .set offset, offset + 4
    .set distance, distance + 4 * numeralCount
    .endr
    .endm

    .text
    .global search
search:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l #hashStart, %d0

    LEVEL 0, 0, 1
    LEVEL 1, 0, 2
    LEVEL 2, 1, 3
    LEVEL 3, 2, 4
    LEVEL 4, 3, 5
    LEVEL 5, 4, 6
    LEVEL 6, 5, 7
    LEVEL 7, 6, 8
    LEVEL 8, 7, 9
    LEVEL 9, 8, 10
    LEVEL 10, 9, 11
    LEVEL 11, 10, 12
    LEVEL 12, 11, 13
    LEVEL 13, 12, 14
    LEVEL 14, 13, 15
    LEVEL 15, 14, 16

    | all letters have a count; what was saved on the stack at each depth tells which ones
    cmp.l #hashEnd, %d0
    bne.s 1f
    pea (%sp)
    jsr onFound
    addq.l #4, %sp
1:
    movem.l (%sp)+, %d1/%a1/%a5
    LOAD_TABLES 15
    jmp (%a5)

finish:
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
