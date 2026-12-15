// ARM946E-S. Font atlases are 256 pixels wide. Store the A3I5 alpha
// codes in nibbles, with the left pixel in the low nibble.
.syntax unified
.arm
.section .text.hudPackFont,"ax",%progbits
.global hudPackFont
.type hudPackFont,%function
hudPackFont:
    push    {r4-r6,lr}
    mov     r6, #7
    orr     r6, r6, r6, lsl #8
    orr     r6, r6, r6, lsl #16
1:  ldmia   r1!, {r3,r4}
    and     r3, r6, r3, lsr #5
    and     r4, r6, r4, lsr #5
    orr     r3, r3, r3, lsr #4
    orr     r4, r4, r4, lsr #4
    and     r5, r3, #255
    and     r3, r3, #0xff0000
    orr     r5, r5, r3, lsr #8
    and     r3, r4, #255
    and     r4, r4, #0xff0000
    orr     r5, r5, r3, lsl #16
    orr     r5, r5, r4, lsl #8
    subs    r2, r2, #1
    str     r5, [r0], #4
    bne     1b
    pop     {r4-r6,pc}
.size hudPackFont,.-hudPackFont

.section .text.hudSampleFont,"ax",%progbits
.global hudSampleFont
.type hudSampleFont,%function
hudSampleFont:
    push    {r4-r11,lr}
    add     r12, sp, #36
    ldmia   r12, {r4-r7}        // height, first x, dx, dy
    mov     r8, #0
1:  lsr     r9, r8, #16
    add     r9, r1, r9, lsl #7
    lsl     r10, r5, #16
    mov     r11, r3
2:  ldrb    r12, [r9, r10, lsr #17]
    tst     r10, #0x10000
    add     r10, r10, r6
    lsrne   r12, r12, #4
    and     r12, r12, #7
    ldrb    lr, [r2, r12]
    subs    r11, r11, #1
    strb    lr, [r0], #1
    bne     2b
    add     r8, r8, r7
    subs    r4, r4, #1
    bne     1b
    pop     {r4-r11,pc}
.size hudSampleFont,.-hudSampleFont

// Separable square max filter. Reuse a single 32-byte horizontal row.
// Each source pixel contributes to [x,x+2e] and [y,y+2e].
.section .text.hudDilate,"ax",%progbits
.global hudDilate
.type hudDilate,%function
hudDilate:
    push    {r4-r10,lr}
    ldr     r4, [sp,#32]
    sub     sp, sp, #32
    lsl     r4, r4, #1
    add     r5, r2, r4
    add     r6, r3, r4
    mul     r7, r5, r6
    mov     r8, #0
1:  subs    r7, r7, #1
    strb    r8, [r0,r7]
    bne     1b
2:  mov     r6, #0
    mov     r7, r2
    // Clear exactly the working row, including the right halo.
    mov     r9, r5
3:  subs    r9, r9, #1
    strb    r6, [sp,r9]
    bne     3b
4:  ldrb    r8, [r1], #1
    cmp     r8, #0
    beq     6f
    add     r9, sp, r6
    mov     r10, r4
5:  ldrb    r12, [r9,r10]
    cmp     r12, r8
    strblo  r8, [r9,r10]
    subs    r10, r10, #1
    bpl     5b
6:  add     r6, r6, #1
    subs    r7, r7, #1
    bne     4b
    mov     r6, r5
7:  subs    r6, r6, #1
    ldrb    r8, [sp,r6]
    cmp     r8, #0
    beq     9f
    add     r9, r0, r6
    mov     r10, r4
8:  ldrb    r12, [r9]
    cmp     r12, r8
    strblo  r8, [r9]
    add     r9, r9, r5
    subs    r10, r10, #1
    bpl     8b
9:  cmp     r6, #0
    bne     7b
    add     r0, r0, r5
    subs    r3, r3, #1
    bne     2b
    add     sp, sp, #32
    pop     {r4-r10,pc}
.size hudDilate,.-hudDilate
