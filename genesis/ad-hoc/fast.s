| The parts of the search that take most of the time, see fast.h for what they do and fast.c for the same in C.
|
| Letters are added in groups of four, in 32 bit registers. Everything else is done for one letter or place after the other.

    .equ lettersMax, 28
    .equ rangeMemorySize, 40 * 1024

    | Range
    .equ rangeBalanceLeast, 4
    .equ rangeBalanceMost, 6
    .equ rangeBalanceWidth, 8
    .equ rangeLetters, 10

    | State
    .equ settled, 0
    .equ low, 28
    .equ high, 56
    .equ open, 84
    .equ openCount, 112
    .equ placeCount, 113
    .equ balance, 114
    .equ least, 116
    .equ most, 144
    .equ balanceLeast, 172
    .equ balanceMost, 174
    .equ used, 176

    .text

| ---------------------------------------------------------------- sorting

| Sorts the letters by their values, highest first. They are gone through in the order from the last time, so that most of
| them are in the right place already.
|
| a0: values, a2: order (changed), a3: where the sorted values go, with a 255 before them
| Changes d0-d3, a2-a5
sortLetters:
    moveq #0, %d1
    moveq #-1, %d2                      | the value before this one
    move.l sortStart, %a4               | skips the ones that are not needed
    jmp (%a4)

    .global sortSteps
sortSteps:
    .irp i, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27
    move.b (%a2)+, %d1                  | the letter
    move.b (%a0, %d1.w), %d0            | its value
    cmp.b %d2, %d0
    bhi.w insert\i
    move.b %d0, %d2
back\i:
    move.b %d2, (%a3)+
    .endr
    rts

    | It has to go further up, what it passes moves down by one
    .irp i, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27
insert\i:
    lea -1(%a2), %a5
    lea -1(%a3), %a4
    move.b -(%a5), 1(%a5)
1:  move.b -(%a4), %d3
    cmp.b %d3, %d0
    bls.s 2f
    move.b %d3, 1(%a4)
    move.b -(%a5), 1(%a5)
    bra.s 1b
2:  move.b %d0, 1(%a4)
    move.b %d1, (%a5)
    bra.w back\i
    .endr

    .global sortStepsEnd
    .equ sortStepsEnd, insert0 - 2

| ---------------------------------------------------------------- small ones

| void subtractRange (Limits* to, const Limits* from, const Range* range)
    .global subtractRange
subtractRange:
    move.l %a2, -(%sp)
    move.l 8(%sp), %a0
    move.l 12(%sp), %a1
    move.l 16(%sp), %a2
    lea rangeLetters(%a2), %a2
    bsr.s 1f
    move.l 8(%sp), %a0
    move.l 12(%sp), %a1
    lea lettersMax(%a0), %a0
    lea lettersMax(%a1), %a1
    bsr.s 1f
    move.l (%sp)+, %a2
    rts

1:  moveq #0, %d1
    move.b wordCount, %d1
    subq.w #1, %d1
2:  move.l (%a1)+, %d0
    sub.l (%a2)+, %d0
    move.l %d0, (%a0)+
    dbra %d1, 2b
    rts

| int tryNumeral (const State* state, const Limits* others, const uint8_t* supply)
    .global tryNumeral
tryNumeral:
    movem.l %d2-%d4/%a2-%a6, -(%sp)     | 32 bytes
    move.l 36(%sp), %a6                 | state
    moveq #0, %d4
    move.b placeCount(%a6), %d4
    subq.w #1, %d4

    move.l 40(%sp), %a1                 | how often there is each letter at least
    bsr.s addSupply
    lea orderLeast, %a2
    lea sortedLeast + 1, %a3
    bsr.w sortLetters
    lea sortedLeast + 1, %a3
    lea high(%a6), %a1
    move.w %d4, %d3
1:  cmpm.b (%a3)+, (%a1)+
    dbcs %d3, 1b
    bcs.s 9f

    move.l 40(%sp), %a1                 | and at most
    lea lettersMax(%a1), %a1
    bsr.s addSupply
    lea orderMost, %a2
    lea sortedMost + 1, %a3
    bsr.w sortLetters
    lea sortedMost + 1, %a3
    lea low(%a6), %a1
1:  cmpm.b (%a1)+, (%a3)+
    dbcs %d4, 1b
    bcs.s 9f

    moveq #1, %d0
    bra.s 8f
9:  moveq #0, %d0
8:  movem.l (%sp)+, %d2-%d4/%a2-%a6
    rts

    | values = (a1) + supply; a0: values
addSupply:
    move.l 48(%sp), %a2                 | 4 more than above, because of the return address
    lea values, %a0
    moveq #0, %d1
    move.b wordCount, %d1
    subq.w #1, %d1
1:  move.l (%a1)+, %d0
    add.l (%a2)+, %d0
    move.l %d0, (%a0)+
    dbra %d1, 1b
    lea values, %a0
    rts

| void makeNext (State* next, const State* state, uint8_t place)
    .global makeNext
makeNext:
    movem.l %d2-%d4/%a2-%a3, -(%sp)     | 20 bytes
    move.l 24(%sp), %a0                 | next
    move.l 28(%sp), %a1                 | state

    moveq #0, %d1
    move.b wordCount, %d1
    subq.w #1, %d1
    move.w %d1, %d2
    lea settled(%a0), %a2
    lea settled(%a1), %a3
1:  move.l (%a3)+, (%a2)+
    dbra %d1, 1b
    lea open(%a0), %a2
    lea open(%a1), %a3
1:  move.l (%a3)+, (%a2)+
    dbra %d2, 1b
    move.l openCount(%a1), openCount(%a0) | and placeCount and balance

    move.w 34(%sp), %d4                 | the place
    moveq #0, %d1
    move.b placeCount(%a1), %d1
    sub.w %d4, %d1
    subq.w #1, %d1                      | how many come after it
    move.b low(%a1, %d4.w), %d2         | the numeral

    lea low(%a0), %a2
    lea low(%a1), %a0
    lea sortedLeast + 1, %a3
    move.w %d4, %d3
    bra.s 4f
1:  move.b (%a0)+, %d0                  | the places before it can't be lower
    cmp.b %d2, %d0
    bcc.s 2f
    move.b %d2, %d0
2:  cmp.b (%a3)+, %d0
    bcc.s 3f
    move.b -1(%a3), %d0
3:  move.b %d0, (%a2)+
4:  dbra %d3, 1b
    move.w %d1, %d3
1:  move.b (%a0)+, %d0                  | the numeral itself is the first one here
    cmp.b (%a3)+, %d0
    bcc.s 3f
    move.b -1(%a3), %d0
3:  move.b %d0, (%a2)+
    dbra %d3, 1b

    move.l 24(%sp), %a2
    lea high(%a2), %a2
    lea high(%a1), %a0
    lea sortedMost + 1, %a3
1:  move.b (%a0)+, %d0                  | the same with the numeral as the last one
    cmp.b (%a3)+, %d0
    bls.s 3f
    move.b -1(%a3), %d0
3:  move.b %d0, (%a2)+
    dbra %d4, 1b
    bra.s 4f
1:  move.b (%a0)+, %d0                  | the places after it can't be higher
    cmp.b %d2, %d0
    bls.s 2f
    move.b %d2, %d0
2:  cmp.b (%a3)+, %d0
    bls.s 3f
    move.b -1(%a3), %d0
3:  move.b %d0, (%a2)+
4:  dbra %d1, 1b

    movem.l (%sp)+, %d2-%d4/%a2-%a3
    rts

| ---------------------------------------------------------------- narrow

| int narrow (State* state)
    .global narrow
narrow:
    movem.l %d2-%d7/%a2-%a6, -(%sp)     | 44 bytes
    move.l 48(%sp), %a6                 | state
    bsr.s narrowOnce
    beq.s 1f                            | nothing changed
    bsr.s narrowOnce
1:  moveq #1, %d0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

    | called with bsr from narrowOnce
dead:
    addq.l #4, %sp
    moveq #0, %d0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

    | Returns with the zero flag set if nothing changed
narrowOnce:
    move.w nextRange, %d0
    cmp.w lastRange, %d0
    bls.s 1f
    jsr forgetRanges
1:
    | Look up what every open place can supply, and add up the balances
    lea open(%a6), %a0
    move.l %a0, %a1                     | the list gets shorter if there are places with a single numeral
    lea used(%a6), %a2
    lea placeRanges, %a3
    lea rangeRows, %a4
    lea rangeMemory + rangeMemorySize / 2, %a5
    moveq #0, %d5                       | the least
    moveq #0, %d6                       | and the most
    moveq #0, %d7
    move.b openCount(%a6), %d7
    bra.s 2f

    | only one numeral is left here
single:
    add.w %d1, %d1
    lea balances, %a4
    move.w (%a4, %d1.w), %d3
    sub.w %d3, balance(%a6)
    lsl.w #4, %d1                       | supplyStride is 32
    lea supply, %a4
    add.w %d1, %a4
    move.l %a6, -(%sp)                  | `settled` is at the start of the state
    moveq #0, %d3
    move.b wordCount, %d3
    subq.w #1, %d3
1:  move.l (%a4)+, %d0
    add.l %d0, (%a6)+
    dbra %d3, 1b
    move.l (%sp)+, %a6
    lea rangeRows, %a4
2:  dbra %d7, nextPlace
    bra.s allFound

missing:
    movem.l %d0-%d1/%a0-%a1, -(%sp)
    moveq #0, %d0
    move.b -(%a2), %d0                  | the two that were just written to `used`
    move.l %d0, -(%sp)
    move.b -(%a2), %d0
    move.l %d0, -(%sp)
    jsr makeRange
    addq.l #8, %sp
    addq.l #2, %a2
    movem.l (%sp)+, %d0-%d1/%a0-%a1
    move.w (%a5, %d2.w), %d3
    bra.s found

nextPlace:
    moveq #0, %d0
    move.b (%a0)+, %d0
    moveq #0, %d1
    move.b low(%a6, %d0.w), %d1
    moveq #0, %d2
    move.b high(%a6, %d0.w), %d2
    cmp.b %d1, %d2
    beq.s single
    blo.w dead                          | makeNext doesn't check this

    move.b %d0, (%a1)+
    move.b %d1, (%a2)+
    move.b %d2, (%a2)+
    add.w %d1, %d1
    add.w %d2, %d2
    add.w (%a4, %d1.w), %d2
    move.w (%a5, %d2.w), %d3
    beq.s missing
found:
    move.w %d3, (%a3)+
    add.w rangeBalanceLeast(%a5, %d3.w), %d5
    add.w rangeBalanceMost(%a5, %d3.w), %d6
    dbra %d7, nextPlace

allFound:
    move.w %d5, balanceLeast(%a6)
    move.w %d6, balanceMost(%a6)
    move.l %a1, %d7
    sub.l %a6, %d7
    sub.w #open, %d7
    move.b %d7, openCount(%a6)
    subq.w #1, %d7
    move.w %d7, placeRangesLast         | -1 if there are none

    | How far the balances could be off in either direction
    move.w balance(%a6), %d0
    move.w %d0, %d1
    sub.w %d5, %d0
    bmi.w dead
    sub.w %d1, %d6
    bmi.w dead
    move.w %d0, spareLeast
    move.w %d6, spareMost

    | Add up the letters
    move.l addLetters, %a4
    jsr (%a4)

    | The numerals have to be the same as the counts, and both are sorted
    lea least(%a6), %a0
    lea orderLeast, %a2
    lea sortedLeast + 1, %a3
    bsr.w sortLetters

    moveq #0, %d5
    move.b placeCount(%a6), %d5
    beq.s 1f
    lea sortedLeast + 1, %a3
    cmp.b letterCount, %d5
    beq.s 2f
1:  lea sortedLeast + 1, %a3
    cmp.b #1, (%a3, %d5.w)              | too many letters
    bhi.w dead
2:
    moveq #0, %d6                       | if something changed
    lea low(%a6), %a1
    move.w %d5, %d4
    bra.s 3f
1:  cmpm.b (%a3)+, (%a1)+
    dbcs %d4, 1b
    bcc.s 4f
    move.b -1(%a3), %d0
    cmp.b high - low - 1(%a1), %d0
    bhi.w dead
    move.b %d0, -1(%a1)
    moveq #1, %d6
3:  dbra %d4, 1b
4:
    lea most(%a6), %a0
    lea orderMost, %a2
    lea sortedMost + 1, %a3
    bsr.w sortLetters
    lea sortedMost + 1, %a3
    lea high(%a6), %a1
    bra.s 3f
1:  cmpm.b (%a1)+, (%a3)+
    dbcs %d5, 1b
    bcc.s 4f
    move.b -1(%a3), %d0
    cmp.b low - high - 1(%a1), %d0
    bcs.w dead
    move.b %d0, -1(%a1)
    moveq #1, %d6
3:  dbra %d5, 1b
4:
    | The balance of each numeral has to make up for the others
    move.w placeRangesLast, %d7
    bmi.s 9f
    move.w spareLeast, %d4
    move.w spareMost, %d5
    move.w %d4, %d0
    cmp.w %d5, %d0
    ble.s 1f
    move.w %d5, %d0
1:  lea placeRanges, %a3
    lea rangeMemory + rangeMemorySize / 2, %a5 | sortLetters needs it for something else
    lea open(%a6), %a0
2:  move.w (%a3)+, %d3
    addq.l #1, %a0
    cmp.w rangeBalanceWidth(%a5, %d3.w), %d0
    blt.s 3f
    dbra %d7, 2b
9:  tst.b %d6
    rts

3:  movem.w %d0/%d7, -(%sp)
    move.w rangeBalanceMost(%a5, %d3.w), %d1
    sub.w %d5, %d1                      | from here
    move.w rangeBalanceLeast(%a5, %d3.w), %d2
    add.w %d4, %d2                      | to here
    moveq #0, %d0
    move.b -1(%a0), %d0
    lea low(%a6, %d0.w), %a1
    move.b (%a1), %d0                   | the lowest numeral
    moveq #0, %d7
    move.b high - low(%a1), %d7         | and the highest
    lea balances, %a4

    add.w %d0, %d0
    add.w %d7, %d7
    lea (%a4, %d0.w), %a2
    lea 2(%a4, %d7.w), %a4              | after the highest
4:  cmp.l %a4, %a2
    bcc.s 8f                            | there is none
    move.w (%a2)+, %d3
    cmp.w %d1, %d3
    blt.s 4b
    cmp.w %d2, %d3
    bgt.s 4b
5:  move.w -(%a4), %d3
    cmp.w %d1, %d3
    blt.s 5b
    cmp.w %d2, %d3
    bgt.s 5b

    sub.l #balances + 2, %a2
    move.l %a2, %d0
    lsr.w #1, %d0
    sub.l #balances, %a4
    move.l %a4, %d7
    lsr.w #1, %d7
    cmp.b (%a1), %d0
    beq.s 6f
    move.b %d0, (%a1)
    moveq #1, %d6
6:  cmp.b high - low(%a1), %d7
    beq.s 7f
    move.b %d7, high - low(%a1)
    moveq #1, %d6
7:  movem.w (%sp)+, %d0/%d7
    dbra %d7, 2b
    tst.b %d6
    rts

8:  addq.l #4, %sp
    bra.w dead

| ---------------------------------------------------------------- adding up the letters

| What is settled and all the ranges together, one of these for every number of groups
    .macro addGroups count, last, from, to
    movem.l settled(%a6), %d0-%d\last
    move.w placeRangesLast, %d7
    bmi.s 2f
    lea placeRanges, %a3
1:  move.l %a5, %a0
    add.w (%a3)+, %a0
    lea \from(%a0), %a0
    .irp i, 0,1,2,3,4,5,6
    .if \i < \count
    add.l (%a0)+, %d\i
    .endif
    .endr
    dbra %d7, 1b
2:  movem.l %d0-%d\last, \to(%a6)
    .endm

    .macro addAll count, last
addLetters\count:
    addGroups \count, \last, rangeLetters, least
    addGroups \count, \last, rangeLetters + 4 * \count, most
    rts
    .endm

    addAll 1, 0
    addAll 2, 1
    addAll 3, 2
    addAll 4, 3
    addAll 5, 4
    addAll 6, 5
    addAll 7, 6

| void prepareFast (void): picks the parts that fit the number of letters
    .global prepareFast
prepareFast:
    moveq #0, %d0
    move.b wordCount, %d0
    lsl.w #2, %d0
    lea 1f - 4, %a0
    move.l (%a0, %d0.w), addLetters

    moveq #lettersMax, %d0
    sub.b letterCount, %d0
    mulu #(sortStepsEnd - sortSteps) / lettersMax, %d0
    add.l #sortSteps, %d0
    move.l %d0, sortStart
    rts
1:  .long addLetters1, addLetters2, addLetters3, addLetters4, addLetters5, addLetters6, addLetters7

    .bss
    .align 2
sortStart: .skip 4
addLetters: .skip 4
values: .skip lettersMax
placeRanges: .skip 2 * lettersMax       | where the ranges of the open places are
placeRangesLast: .skip 2
spareLeast: .skip 2
spareMost: .skip 2
