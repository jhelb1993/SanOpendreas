// ARM946E-S. r0 = RGB555 output, r1 = optional alpha output,
// r2 = DTEX texels, r3 = palette, stack = pixel count and alpha for index 0.
// Decode one input byte per iteration for packed formats. The DS minimum
// texture is 8x8, so every valid row ends on a byte boundary.
.syntax unified
.arm
.macro decode name, bits, alphaBits=0
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
    push    {r4-r8,lr}
    ldr     r4, [sp,#24]
.if \alphaBits
    adr     r5, 4f
.else
    ldr     r5, [sp,#28]
.endif
    cmp     r1, #0
    beq     2f
1:  ldrb    r6, [r2], #1
.rept 8 / (\bits + \alphaBits)
    and     r7, r6, #((1 << \bits) - 1)
    lsl     r8, r7, #1
    ldrh    r8, [r3,r8]
.if \alphaBits
    ldrb    r7, [r5,r6,lsr #\bits]
.else
    cmp     r7, #0
    moveq   r7, r5
    movne   r7, #255
.endif
    orr     r8, r8, #0x8000
    strb    r7, [r1], #1
    strh    r8, [r0], #2
.if (\bits + \alphaBits) < 8
    lsr     r6, r6, #\bits
.endif
.endr
    subs    r4, r4, #(8 / (\bits + \alphaBits))
    bne     1b
    pop     {r4-r8,pc}
2:  ldrb    r6, [r2], #1
.rept 8 / (\bits + \alphaBits)
    and     r7, r6, #((1 << \bits) - 1)
    lsl     r7, r7, #1
    ldrh    r8, [r3,r7]
.if (\bits + \alphaBits) < 8
    lsr     r6, r6, #\bits
.endif
    orr     r8, r8, #0x8000
    strh    r8, [r0], #2
.endr
    subs    r4, r4, #(8 / (\bits + \alphaBits))
    bne     2b
    pop     {r4-r8,pc}
.size \name,.-\name
// floor(code * 255 / maxCode), identical to the C++ decoder.
.if \alphaBits == 3
4:  .byte 0,36,72,109,145,182,218,255
.elseif \alphaBits == 5
4:  .byte 0,8,16,24,32,41,49,57,65,74,82,90,98,106,115,123
    .byte 131,139,148,156,164,172,180,189,197,205,213,222,230,238,246,255
.endif
.endm
decode decodePal4,   2
decode decodePal16,  4
decode decodePal256, 8
decode decodeA3I5,   5, 3
decode decodeA5I3,   3, 5

.section .text.decodeDirect,"ax",%progbits
.global decodeDirect
.type decodeDirect,%function
decodeDirect:
    ldr     r3, [sp]
    cmp     r1, #0
    beq     2f
1:  ldrh    r12, [r2], #2
    tst     r12, #0x8000
    orr     r12, r12, #0x8000
    strh    r12, [r0], #2
    movne   r12, #255
    moveq   r12, #0
    strb    r12, [r1], #1
    subs    r3, r3, #1
    bne     1b
    bx      lr
2:  ldrh    r12, [r2], #2
    subs    r3, r3, #1
    orr     r12, r12, #0x8000
    strh    r12, [r0], #2
    bne     2b
    bx      lr
.size decodeDirect,.-decodeDirect
