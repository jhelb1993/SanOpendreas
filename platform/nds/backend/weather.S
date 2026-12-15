// ARM946E-S precipitation. All world coordinates use 1/256 metre units.
.syntax unified
.arm
.macro routine name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// Wrap relative to the lower edge of a half-open interval.
.macro wrap value, base
    sub     \value, \value, \base
1:
    cmp     \value, #0
    addlt   \value, \value, r8
    blt     1b
2:
    cmp     \value, r8
    subge   \value, \value, r8
    bge     2b
    add     \value, \value, \base
.endm

// drops, count, {dx, dy, dz, left, bottom, width}
routine weatherDrift
    cmp     r1, #0
    bxle    lr
    push    {r4-r10,lr}
    ldmia   r2, {r3-r8}
3:
    ldmia   r0, {r9,r10,ip}
    add     r9, r9, r3
    add     r10, r10, r4
    add     ip, ip, r5
    wrap    r9, r6
    wrap    r10, r7
    stmia   r0!, {r9,r10,ip}
    subs    r1, r1, #1
    bne     3b
    pop     {r4-r10,pc}
.size weatherDrift, .-weatherDrift

// GX VTX_16: pack X/Z, sign extend -Y. Camera scale is 4.
.macro vertex x, y, z, tmp, depth, twice=0
    lsl     \tmp, \x, #18
    lsr     \tmp, \tmp, #16
    orr     \tmp, \tmp, \z, lsl #18
    lsl     \depth, \y, #18
    asr     \depth, \depth, #16
    str     \tmp, [r0]
    str     \depth, [r0]
.if \twice
    str     \tmp, [r0]
    str     \depth, [r0]
.endif
.endm

// VTX_16, drops, count, {camera[3], trail[3], head, tail}
routine weatherStreaks
    cmp     r2, #0
    bxle    lr
    push    {r4-r11,lr}
    ldmia   r3, {r4-r6}
1:
    ldmia   r1!, {r7-r9}
    ldr     ip, [r3,#24]
    sub     r7, r7, r4
    rsb     r8, r8, r5
    sub     r9, r9, r6
    str     ip, [r0,#-12]
    vertex  r7,r8,r9,r10,r11
    add     ip, r3, #12
    ldmia   ip, {r10,r11,lr}
    ldr     ip, [r3,#28]
    sub     r7, r7, r10
    add     r8, r8, r11
    sub     r9, r9, lr
    str     ip, [r0,#-12]
    vertex  r7,r8,r9,r10,r11,1
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r11,pc}
.size weatherStreaks, .-weatherStreaks

// VTX_16, splashes, count, {camera[3], left, bottom, width, elapsed}
routine weatherSplashes
    cmp     r2, #0
    bxle    lr
    push    {r4-r11,lr}
    ldmia   r3, {r4-r6}
1:
    ldrb    ip, [r1,#12]
    cmp     ip, #8
    bhs     3f
    ldmia   r1, {r7-r9}
    add     lr, r3, #12
    ldmia   lr, {r10,r11,lr}
    sub     r10, r7, r10
    sub     r11, r8, r11
    cmp     r10, lr
    cmplo   r11, lr
    bhs     2f
    sub     r7, r7, r4
    rsb     r8, r8, r5
    sub     r9, r9, r6
    add     lr, ip, ip, lsl #2
    add     lr, lr, #12
    vertex  r7,r8,r9,r10,r11
    sub     r7, r7, lr
    add     r9, r9, #20
    add     r9, r9, ip
    add     r9, r9, ip, lsl #1
    vertex  r7,r8,r9,r10,r11,1
    add     r7, r7, lr
    ldr     r10, [r1,#8]
    sub     r10, r10, r6
    vertex  r7,r8,r10,ip,r11
    add     r7, r7, lr
    sub     r8, r8, lr, lsr #1
    vertex  r7,r8,r9,r10,r11,1
    ldrb    ip, [r1,#12]
    ldr     lr, [r3,#24]
    add     ip, ip, lr
    b       4f
2:
    mov     ip, #8
4:
    strb    ip, [r1,#12]
3:
    add     r1, r1, #16
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r11,pc}
.size weatherSplashes, .-weatherSplashes
