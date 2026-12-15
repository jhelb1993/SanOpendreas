.syntax unified
.arm
// r2 counts aligned groups of eight RGB555 entries. Transfer two
// groups per iteration and handle a single leftover without a loop.
.section .text.opaquePaletteBlocks,"ax",%progbits
.global opaquePaletteBlocks
.type opaquePaletteBlocks,%function
opaquePaletteBlocks:
    push    {r4-r10,lr}
    mov     r3, #0x8000
    orr     r3, r3, r3, lsl #16
    cmp     r2, #2
    blo     2f
1:  ldmia   r1!, {r4-r10,r12}
    sub     r2, r2, #2
    orr     r4, r4, r3
    orr     r5, r5, r3
    orr     r6, r6, r3
    orr     r7, r7, r3
    orr     r8, r8, r3
    orr     r9, r9, r3
    orr     r10, r10, r3
    orr     r12, r12, r3
    cmp     r2, #2
    stmia   r0!, {r4-r10,r12}
    bhs     1b
2:  cmp     r2, #0
    popeq   {r4-r10,pc}
    ldmia   r1, {r4-r7}
    orr     r4, r4, r3
    orr     r5, r5, r3
    orr     r6, r6, r3
    orr     r7, r7, r3
    stmia   r0, {r4-r7}
    pop     {r4-r10,pc}
.size opaquePaletteBlocks,.-opaquePaletteBlocks
