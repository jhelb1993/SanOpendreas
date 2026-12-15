.syntax unified
.arm

// r0 output Local, r1/r2 inputs, r3 first weight, second = 4096 - first.
// Preserve the original two independent Q12 roundings for rotations.
.section .text.animBlendPair,"ax",%progbits
.balign 4
.global animBlendPair
.type animBlendPair,%function
animBlendPair:
    push    {r4-r11,lr}
    ldmia   r1!, {r4-r7}
    ldmia   r2!, {r8-r11}
    smull   ip, lr, r4, r8
    smlal   ip, lr, r5, r9
    smlal   ip, lr, r6, r10
    smlal   ip, lr, r7, r11
    cmp     lr, #0
    rsb     ip, r3, #4096
    rsblt   ip, ip, #0
.macro pair a,b
    mul     lr, \a, r3
    mul     \a, \b, ip
    asr     lr, lr, #12
    add     \a, lr, \a, asr #12
.endm
    pair    r4,r8
    pair    r5,r9
    pair    r6,r10
    pair    r7,r11
    stmia   r0!, {r4-r7}
    rsb     ip, r3, #4096
.rept 3
    ldr     r4, [r1], #4
    ldr     r5, [r2], #4
    smull   r6, r7, r4, r3
    smlal   r6, r7, r5, ip
    lsr     r6, r6, #12
    orr     r6, r6, r7, lsl #20
    str     r6, [r0], #4
.endr
    pop     {r4-r11,pc}
.size animBlendPair, .-animBlendPair

.section .text.animOverlay,"ax",%progbits
.balign 4
.global animOverlay
.type animOverlay,%function
animOverlay:
    push    {r4-r11}
    ldmia   r0, {r4-r7}
    ldmia   r1, {r8-r11}
    mul     ip, r4, r8
    mla     ip, r5, r9, ip
    mla     ip, r6, r10, ip
    mla     ip, r7, r11, ip
    cmp     ip, #0
.macro overlay a,b
    rsblt   \b, \b, #0
    sub     \b, \b, \a
    mul     ip, \b, r2
    add     \a, \a, ip, asr #12
.endm
    overlay r4,r8
    overlay r5,r9
    overlay r6,r10
    overlay r7,r11
    stmia   r0, {r4-r7}
    pop     {r4-r11}
    bx      lr
.size animOverlay, .-animOverlay

// Two signed xyz keys, fractional time and translation shift on stack.
.section .text.animTransKeys,"ax",%progbits
.balign 4
.global animTransKeys
.type animTransKeys,%function
animTransKeys:
    push    {r4-r6,lr}
    ldr     r4, [sp, #16]
.irp offset,0,2,4
    ldrsh   r5, [r1, #\offset]
    ldrsh   r6, [r2, #\offset]
    sub     r6, r6, r5
    mul     ip, r6, r3
    lsl     r5, r5, r4
    lsl     ip, ip, r4
    add     r5, r5, ip, asr #12
    str     r5, [r0], #4
.endr
    pop     {r4-r6,pc}
.size animTransKeys, .-animTransKeys

// Scale only the rotation rows. Translation is in world units.
.section .text.animScaleBones,"ax",%progbits
.balign 4
.global animScaleBones
.type animScaleBones,%function
animScaleBones:
    cmp     r2, #0
    bxeq    lr
    push    {r4-r6,lr}
1:
    ldr     r3, [r1], #4
    cmp     r3, #4096
    addeq   r0, r0, #48
    beq     3f
    mov     r4, #9
2:
    ldr     ip, [r0]
    smull   r5, r6, ip, r3
    lsr     r5, r5, #12
    orr     r5, r5, r6, lsl #20
    str     r5, [r0], #4
    subs    r4, r4, #1
    bne     2b
    add     r0, r0, #12
3:
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r6,pc}
.size animScaleBones, .-animScaleBones
