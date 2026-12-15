.syntax unified
.cpu arm946e-s
.arm

@ Nonnegative finite distances have the same unsigned and float order.
@ Keep earlier pool slots first on ties, including zero for dragged peds.
.section .text.pedVisibleInsert,"ax",%progbits
.global pedVisibleInsert
.type pedVisibleInsert,%function
pedVisibleInsert:
    add     r0, r0, r1, lsl #3
    cmp     r1, #0
    beq     2f
1:
    ldr     ip, [r0,#-4]
    cmp     ip, r3
    bls     2f
    str     ip, [r0,#4]
    ldr     ip, [r0,#-8]
    str     ip, [r0], #-8
    subs    r1, r1, #1
    bne     1b
2:
    stmia   r0, {r2,r3}
    bx      lr
.size pedVisibleInsert, .-pedVisibleInsert

@ Use monotonic binary32 distance squares. Boundaries are inclusive.
.section .text.pedPoseRateSquared,"ax",%progbits
.balign 4
.global pedPoseRateSquared
.type pedPoseRateSquared,%function
pedPoseRateSquared:
    ldr     r1, =0x42c80000     @ 100
    ldr     r2, =0x43c80000     @ 400
    ldr     r3, =0x44610000     @ 900
    cmp     r0, r1
    movlo   r0, #1
    bxlo    lr
    cmp     r0, r2
    movlo   r0, #2
    bxlo    lr
    cmp     r0, r3
    movlo   r0, #3
    movhs   r0, #4
    bx      lr
.size pedPoseRateSquared, .-pedPoseRateSquared
.ltorg

@ Upright pedestrian: Rx(-90 degrees) * Ry(heading), then translation.
@ r0 = MATRIX_MULT4x3 port, r1/r2 = Q12 sine/cosine, r3 = Q12 XYZ.
.section .text.gxPedMatrix,"ax",%progbits
.balign 4
.global gxPedMatrix
.type gxPedMatrix,%function
gxPedMatrix:
    mov     ip, #0
    str     r2, [r0]
    str     ip, [r0]
    rsb     r1, r1, #0
    str     r1, [r0]
    str     r1, [r0]
    str     ip, [r0]
    rsb     r2, r2, #0
    str     r2, [r0]
    str     ip, [r0]
    mov     r1, #4096
    str     r1, [r0]
    str     ip, [r0]
    ldmia   r3, {r1-r3}
    str     r1, [r0]
    str     r2, [r0]
    str     r3, [r0]
    bx      lr
.size gxPedMatrix, .-gxPedMatrix

@ Four slots. Emit Q12 weights in active order and return mask/count.
@ Round after scaling, matching (int)(weight * 4096.f + .5f).
.section .text.pedAnimWeights,"ax",%progbits
.global pedAnimWeights
.type pedAnimWeights,%function
pedAnimWeights:
    push    {r4-r7,lr}
    mov     r3, #1
    mov     r4, #0
    mov     r5, #0
1:
    ldrb    ip, [r0,#4]
    cmp     ip, #0
    beq     3f
    ldr     r6, [r0]
    cmp     r6, #0
    ble     3f
    mov     ip, r6, lsr #23
    cmp     ip, #137
    bhs     4f
    rsb     ip, ip, #145
    mov     r7, r6, lsl #8
    orr     r7, r7, #0x80000000
    mov     r7, r7, lsr ip
    add     r7, r7, #1
    mov     r7, r7, lsr #1
    @ The float just below 0.5/4096 rounds up when adding 0.5.
    ldr     ip, =0x38ffffff
    cmp     r6, ip
    moveq   r7, #1
    str     r7, [r2], #4
    orr     r4, r4, r3
    add     r5, r5, #1
3:
    add     r0, r0, r1
    mov     r3, r3, lsl #1
    cmp     r3, #16
    blo     1b
    mov     r0, r4
    mov     r1, r5
    pop     {r4-r7,pc}
4:
    mvn     r0, #0
    mov     r1, #0
    pop     {r4-r7,pc}
.size pedAnimWeights, .-pedAnimWeights
.ltorg
