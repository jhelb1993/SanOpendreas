// CWaterLevel. Bounds are signed metres, queries are in 1/128 m.
.syntax unified
.arm
.macro routine name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// Return the first matching index or count. Reject on X before reading Y.
.macro scan name, visible
routine \name
    push    {r4-r8,lr}
.if \visible
    ldmia   r2, {r4-r7}          // left, bottom, right, top
.else
    mov     r4, r2
    mov     r5, r3
    mov     r6, r2
    mov     r7, r3
.endif
    mov     ip, #0
1:
    cmp     ip, r1
    bhs     3f
    ldrsh   r8, [r0]
    ldrsh   lr, [r0,#4]
    cmp     r6, r8, lsl #7
    blt     2f
    cmp     r4, lr, lsl #7
    bgt     2f
    ldrsh   r8, [r0,#2]
    ldrsh   lr, [r0,#6]
    cmp     r7, r8, lsl #7
    blt     2f
    cmp     r5, lr, lsl #7
.if \visible
    bgt     2f
    ldrb    lr, [r3,#25]
    tst     lr, #1
    bne     3f
.else
    ble     3f
.endif
2:
.if \visible
    add     r3, r3, #28
.endif
    add     r0, r0, #8
    add     ip, ip, #1
    b       1b
3:
    mov     r0, ip
    pop     {r4-r8,pc}
.size \name, .-\name
.endm
scan waterFindPoint, 0
scan waterFindVisible, 1

// Two Q12 horizontal interpolations followed by a vertical one, in cm.
routine waterQuadHeight
    push    {r4,lr}
    ldrsh   r3, [r0]
    ldrsh   r4, [r0,#2]
    ldrsh   ip, [r0,#4]
    ldrsh   lr, [r0,#6]
    sub     r4, r4, r3
    sub     lr, lr, ip
    mul     r0, r1, r4
    mul     r4, r1, lr
    add     r3, r3, r0, asr #12
    add     ip, ip, r4, asr #12
    sub     ip, ip, r3
    mul     r1, r2, ip
    add     r0, r3, r1, asr #12
    pop     {r4,pc}
.size waterQuadHeight, .-waterQuadHeight

// Keep a bit per winding. Zero cross products lie on the boundary.
routine waterTriangle
    push    {r4-r11,lr}
    ldrsh   r4, [r0,#4]
    ldrsh   r5, [r0,#12]
    mov     r3, #0
    add     lr, r0, #6
1:
    ldrsh   r6, [r0]
    ldrsh   r7, [r0,#8]
    sub     r8, r6, r4
    sub     r9, r2, r5, lsl #7
    sub     r10, r7, r5
    sub     r11, r1, r4, lsl #7
    smull   r4, r5, r9, r8
    smull   r8, r9, r11, r10
    subs    r4, r4, r8
    sbc     r5, r5, r9
    orrs    ip, r4, r5
    beq     2f
    cmp     r5, #0
    orrmi   r3, r3, #1
    orrpl   r3, r3, #2
2:
    mov     r4, r6
    mov     r5, r7
    add     r0, r0, #2
    cmp     r0, lr
    blo     1b
    cmp     r3, #3
    movne   r0, #1
    moveq   r0, #0
    pop     {r4-r11,pc}
.size waterTriangle, .-waterTriangle
