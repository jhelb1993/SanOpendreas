.syntax unified
.cpu arm946e-s
.arm

@ Decode binary32 by shifting the hidden bit to bit 31. A register shift
@ >= 32 yields zero. Saturation only shortens distances beyond the map.
.macro coord src, dst, shift
    mov     \dst, \src, lsl #1
    mov     \shift, \dst, lsr #24
    mov     \dst, \dst, lsl #7
    orr     \dst, \dst, #0x80000000
    cmp     \shift, #139
    rsblo   \shift, \shift, #155
    movlo   \dst, \dst, lsr \shift
    movhs   \dst, #32768
    subhs   \dst, \dst, #1
    cmp     \src, #0
    rsbmi   \dst, \dst, #0
.endm

.section .text.agentXY,"ax",%progbits
.global agentXY
.type agentXY,%function
agentXY:
    coord   r0, r2, ip
    coord   r1, r3, ip
    mov     r2, r2, lsl #16
    mov     r0, r3, lsl #16
    orr     r0, r0, r2, lsr #16
    bx      lr
.size agentXY, .-agentXY

.section .text.agentInBox,"ax",%progbits
.global agentInBox
.type agentInBox,%function
agentInBox:
    push    {r4,lr}
    coord   r1, ip, r4
    mov     r1, r0, lsl #16
    subs    ip, ip, r1, asr #16
    rsbmi   ip, ip, #0
    cmp     ip, r3
    movhi   r0, #0
    pophi   {r4,pc}
    coord   r2, ip, r4
    subs    ip, ip, r0, asr #16
    rsbmi   ip, ip, #0
    cmp     ip, r3
    movls   r0, #1
    movhi   r0, #0
    pop     {r4,pc}
.size agentInBox, .-agentInBox

.section .text.agentNearMask,"ax",%progbits
.global agentNearMask
.type agentNearMask,%function
agentNearMask:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r7,lr}
    mov     r4, r2, lsl #16
    rsb     r4, r3, r4, asr #16
    rsb     r2, r3, r2, asr #16
    mov     r3, r3, lsl #1
    mov     r5, #1
    mov     r6, #0
1:
    ldrsh   r7, [r0]
    ldrsh   ip, [r0,#2]
    sub     r7, r7, r4
    sub     ip, ip, r2
    cmp     r7, r3
    cmpls   ip, r3
    orrls   r6, r6, r5
    add     r0, r0, #4
    mov     r5, r5, lsl #1
    subs    r1, r1, #1
    bne     1b
    mov     r0, r6
    pop     {r4-r7,pc}
.size agentNearMask, .-agentNearMask

@ Out-of-range inputs always go through the original floating-point test.
.macro fixed ptr, offset, dst, frac, limit
    ldr     ip, [\ptr,#\offset]
    mov     \dst, ip, lsl #1
    mov     lr, \dst, lsr #24
    cmp     lr, #\limit
    bhs     9f
    mov     \dst, \dst, lsl #7
    orr     \dst, \dst, #0x80000000
    rsb     lr, lr, #(158-\frac)
    mov     \dst, \dst, lsr lr
    cmp     ip, #0
    rsbmi   \dst, \dst, #0
.endm

.macro delta offset, dst
    fixed   r0, \offset, r6, 6, 140
    fixed   r3, \offset, \dst, 6, 140
    sub     \dst, \dst, r6
    add     ip, \dst, #8192
    cmp     ip, #16384
    bhi     9f
.endm

.macro project axis
    fixed   \axis, 0, r6, 10, 128
    fixed   \axis, 4, r7, 10, 128
    smulbb  r0, r4, r6
    smlabb  r0, r5, r7, r0
.endm

.section .text.trafficLaneCandidate,"ax",%progbits
.global trafficLaneCandidate
.type trafficLaneCandidate,%function
trafficLaneCandidate:
    push    {r4-r7,lr}
    delta   0, r4
    delta   4, r5
    @ |delta| <= 128 m, |axis| < 2. Q6 position differences and Q10
    @ axes give < 2*(2*2/64 + 128/1024) m error per Q16 projection.
    project r2
    cmp     r0, #0
    rsbmi   r0, r0, #0
    cmp     r0, #0x3c000       @ 3.75 m covers the widest lane (3.2 m)
    bhi     .Lreject
    project r1
    cmn     r0, #0x8000       @ keep half a metre behind the origin
    bmi     .Lreject
9:
    mov     r0, #1
    pop     {r4-r7,pc}
.Lreject:
    mov     r0, #0
    pop     {r4-r7,pc}
.size trafficLaneCandidate, .-trafficLaneCandidate

@ r0 = pos/right/fwd, r1 = bmin/bmax, r2 = point, r3 = radius.
@ Per axis: three Q6 deltas times Q10 directions introduce < 0.57 m
@ error. Two metres cover this, bound truncation and up to 1 m radius.
.section .text.pedVehicleCandidate,"ax",%progbits
.global pedVehicleCandidate
.type pedVehicleCandidate,%function
pedVehicleCandidate:
    cmp     r3, #0x3f800000
    movhi   r0, #1
    bxhi    lr
    push    {r4-r8,lr}
    mov     r3, r2
    delta   0, r4
    delta   4, r5
    delta   8, r7
    add     r0, r0, #12
    mov     r8, #2
1:
    fixed   r0, 0, r6, 10, 128
    smulbb  r2, r4, r6
    fixed   r0, 4, r6, 10, 128
    smlabb  r2, r5, r6, r2
    fixed   r0, 8, r6, 10, 128
    smlabb  r2, r7, r6, r2
    fixed   r1, 0, r6, 6, 140
    add     ip, r2, #0x20000
    cmp     ip, r6, lsl #10
    blt     2f
    fixed   r1, 12, r6, 6, 140
    sub     ip, r2, #0x20000
    cmp     ip, r6, lsl #10
    bgt     2f
    add     r0, r0, #12
    add     r1, r1, #4
    subs    r8, r8, #1
    bne     1b
9:
    mov     r0, #1
    pop     {r4-r8,pc}
2:
    mov     r0, #0
    pop     {r4-r8,pc}
.size pedVehicleCandidate, .-pedVehicleCandidate

@ Return 1 inside, -1 outside, 0 on uncertain edges in r0.
@ r1 contains packed Q6 deltas for the facing test on inside results.
.section .text.agentRangeXY,"ax",%progbits
.global agentRangeXY
.type agentRangeXY,%function
agentRangeXY:
    push    {r4-r7,lr}
    mov     r3, r1
    mov     ip, r2
    @ Nonnegative range <128. Convert to Q6, truncating toward zero.
    cmp     ip, #0x43000000
    bhs     9f
    mov     r7, ip, lsl #8
    orr     r7, r7, #0x80000000
    mov     ip, ip, lsr #23
    rsb     ip, ip, #152
    mov     r7, r7, lsr ip
    delta   0, r4
    delta   4, r5
    smulbb  r2, r4, r4
    smlabb  r2, r5, r5, r2
    @ Each delta loses <2 units, the radius <1. Pad by 4 Q6 units.
    add     ip, r7, #4
    smulbb  ip, ip, ip
    cmp     r2, ip
    mvnhi   r0, #0
    pophi   {r4-r7,pc}
    subs    ip, r7, #4
    ble     9f
    smulbb  ip, ip, ip
    cmp     r2, ip
    bhs     9f
    mov     r1, r5, lsl #16
    mov     r4, r4, lsl #16
    orr     r1, r1, r4, lsr #16
    mov     r0, #1
    pop     {r4-r7,pc}
9:
    mov     r0, #0
    pop     {r4-r7,pc}
.size agentRangeXY, .-agentRangeXY

@ Forward = (-sin,cos) in libnds Q12. Allow two Q6 units per component
@ plus a rounding margin before deciding which side of the plane.
.section .text.agentFacing,"ax",%progbits
.global agentFacing
.type agentFacing,%function
agentFacing:
    rsb     r1, r1, #0
    smulbb  r3, r0, r1
    smlatb  r3, r0, r2, r3
    mov     r0, #0
    cmp     r3, #0x5000
    movgt   r0, #1
    cmn     r3, #0x5000
    mvnlt   r0, #0
    bx      lr
.size agentFacing, .-agentFacing

@ CTaskComplexEvasiveDiveAndGetUp. Keep borderline cases for the
@ original normalized velocity comparison including its speed cutoff.
.section .text.pedThreatCandidate,"ax",%progbits
.global pedThreatCandidate
.type pedThreatCandidate,%function
pedThreatCandidate:
    push    {r4-r8,lr}
    mov     r3, r2
    fixed   r1, 0, r7, 14, 128
    fixed   r1, 4, r8, 14, 128
    smulbb  r2, r7, r7
    smlabb  r2, r8, r8, r2
    cmp     r2, #0x160000     @ conservative speed filter before .075 m/tick
    blo     2f
    delta   0, r4
    delta   4, r5
    @ Q20 projection error < 2*(2*2/64 + 128/16384) = 0.141.
    smulbb  r2, r4, r7
    smlabb  r2, r5, r8, r2
    cmn     r2, #0x40000
    blt     2f
    smulbb  r2, r4, r8
    smulbb  ip, r5, r7
    subs    r2, r2, ip
    rsbmi   r2, r2, #0
    @ 2 * L1 speed bounds 1.8 * Euclidean speed from above.
    cmp     r7, #0
    rsbmi   r7, r7, #0
    cmp     r8, #0
    rsbmi   r8, r8, #0
    add     ip, r7, r8
    sub     r2, r2, #0x40000
    cmp     r2, ip, lsl #7
    bgt     2f
9:
    mov     r0, #1
    pop     {r4-r8,pc}
2:
    mov     r0, #0
    pop     {r4-r8,pc}
.size pedThreatCandidate, .-pedThreatCandidate

@ Convert the nine normalized camera coefficients once per camera update.
.section .text.pedCameraAxes,"ax",%progbits
.global pedCameraAxes
.type pedCameraAxes,%function
pedCameraAxes:
    push    {lr}
    mov     r2, #9
1:
    fixed   r0, 0, r3, 12, 128
    strh    r3, [r1], #2
    add     r0, r0, #4
    subs    r2, r2, #1
    bne     1b
9:
    pop     {pc}
.size pedCameraAxes, .-pedCameraAxes

@ Dot Q6 displacements with Q12 axes and reduce to Q8 before the
@ slope multiply. The right vector always has a zero vertical term.
.macro cameraDot offset, vertical
    ldrsh   ip, [r1,#\offset]
    ldrsh   lr, [r1,#(\offset+2)]
    smulbb  r0, r4, ip
    smlabb  r0, r5, lr, r0
.if \vertical
    ldrsh   ip, [r1,#(\offset+4)]
    smlabb  r0, r7, ip, r0
.endif
    mov     r0, r0, asr #10
.endm

@ Keep the smallest signed plane clearance in Q20. A half metre
@ covers two projection errors (<0.20 m each), Q12 slope rounding
@ and radius truncation at |delta| <= 128 m and radius < 8 m.
.macro cameraPlane slope, scale
    cmp     r0, #0
    rsbmi   r0, r0, #0
    ldr     ip, =\slope
    ldr     lr, =\scale
    mul     r3, r6, ip
    mla     r3, r2, lr, r3
    sub     r3, r3, r0, lsl #12
    cmp     r3, r8
    movlt   r8, r3
.endm

.section .text.pedCull,"ax",%progbits
.global pedCull
.type pedCull,%function
pedCull:
    push    {r4-r8,lr}
    cmp     r2, #0x41000000
    bhs     9f
    mov     ip, r2, lsr #23
    rsb     ip, ip, #150
    mov     r2, r2, lsl #8
    orr     r2, r2, #0x80000000
    mov     r2, r2, lsr ip
    delta   0, r4
    delta   4, r5
    delta   8, r7
    cameraDot 0, 1
    mov     r6, r0
    add     r8, r6, r2
    cmp     r8, #-128
    blt     2f
    mov     r8, r8, lsl #12
    cameraDot 6, 0
    cameraPlane 3153, 5202
    cameraDot 12, 1
    cameraPlane 2365, 4751
    cmp     r8, #0x80000
    movgt   r0, #1
    popgt   {r4-r8,pc}
    cmn     r8, #0x80000
    bge     9f
2:
    mvn     r0, #0
    pop     {r4-r8,pc}
9:
    mov     r0, #0
    pop     {r4-r8,pc}
.size pedCull, .-pedCull
.ltorg

// CPed AI LOD. Each delta can lose <2 Q6 units, so keep four units
// clear of both distance thresholds and retry ambiguous cases in float.
.section .text.agentThinkPeriod,"ax",%progbits
.balign 4
.global agentThinkPeriod
.type agentThinkPeriod,%function
agentThinkPeriod:
    push    {r4-r6,lr}
    mov     r3, r1
    delta   0, r4
    delta   4, r5
    smulbb  r2, r4, r4
    smlabb  r2, r5, r5, r2
    mov     r0, #1
    mov     r1, #(13*64-4)
    smulbb  r3, r1, r1
    cmp     r2, r3
    poplo   {r4-r6,pc}
    add     r1, r1, #8
    smulbb  r3, r1, r1
    cmp     r2, r3
    bls     9f
    mov     r0, #2
    mov     r1, #(25*64)
    sub     r1, r1, #4
    smulbb  r3, r1, r1
    cmp     r2, r3
    poplo   {r4-r6,pc}
    add     r1, r1, #8
    smulbb  r3, r1, r1
    cmp     r2, r3
    movhi   r0, #4
    pophi   {r4-r6,pc}
9:
    mov     r0, #0
    pop     {r4-r6,pc}
.size agentThinkPeriod, .-agentThinkPeriod
