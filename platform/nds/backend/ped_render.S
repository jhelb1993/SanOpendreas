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

.section .text.pedPoseRate,"ax",%progbits
.global pedPoseRate
.type pedPoseRate,%function
pedPoseRate:
    mov     r1, r0, lsr #20
    mov     r0, #1
    cmp     r1, #0x410
    blo     1f
    sub     r1, r1, #0x410
    cmp     r1, #2          @ 10 m
    addhs   r0, r0, #1
    cmp     r1, #10         @ 20 m
    addhs   r0, r0, #1
    cmp     r1, #15         @ 30 m
    addhs   r0, r0, #1
1:
    bx      lr
.size pedPoseRate, .-pedPoseRate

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
