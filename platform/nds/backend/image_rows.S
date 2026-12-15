.syntax unified
.arm

// RGB555 nearest-neighbour sampling. r3 is the unsigned Q16 step.
.section .text.menuRgbRow,"ax",%progbits
.balign 4
.global menuRgbRow
.type menuRgbRow,%function
menuRgbRow:
    cmp     r2, #0
    bxeq    lr
    push    {r4,lr}
    mov     r4, #0
1:
    lsr     ip, r4, #16
    add     ip, r1, ip, lsl #1
    ldrh    ip, [ip]
    add     r4, r4, r3
    strh    ip, [r0], #2
    subs    r2, r2, #1
    bne     1b
    pop     {r4,pc}
.size menuRgbRow, .-menuRgbRow

// Indexed map. Out-of-range indices produce opaque black.
.section .text.menuMapRow,"ax",%progbits
.balign 4
.global menuMapRow
.type menuMapRow,%function
menuMapRow:
    cmp     r2, #0
    bxeq    lr
    push    {r4-r6,lr}
    ldr     r4, [sp, #16]
    ldr     r5, [sp, #20]
    mov     r6, #0
1:
    ldrb    ip, [r1, r6, lsr #16]
    add     r6, r6, r3
    cmp     ip, r5
    addlo   ip, r4, ip, lsl #1
    ldrhlo  ip, [ip]
    movhs   ip, #0
    orr     ip, ip, #0x8000
    strh    ip, [r0], #2
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r6,pc}
.size menuMapRow, .-menuMapRow

// Composite one clothing row over the base. Equal widths need no DDA.
.macro outfit name, scaled
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
    cmp     r3, #0
    bxeq    lr
.if \scaled
    push    {r4-r6,lr}
    mov     r4, r3
    ldr     r5, [sp, #16]
    mov     r6, #0
.endif
1:
    ldrb    ip, [r2]
    cmp     ip, #0
    ldrheq  ip, [r0]
    ldrhne  ip, [r1]
    orr     ip, ip, #0x8000
    strh    ip, [r0], #2
.if \scaled
    add     r6, r6, r5
2:
    cmp     r6, r4
    subhs   r6, r6, r4
    addhs   r1, r1, #2
    addhs   r2, r2, #1
    bhi     2b
.else
    add     r1, r1, #2
    add     r2, r2, #1
.endif
    subs    r3, r3, #1
    bne     1b
.if \scaled
    pop     {r4-r6,pc}
.else
    bx      lr
.endif
.size \name, .-\name
.endm
outfit outfitRow, 0
outfit outfitScaledRow, 1
