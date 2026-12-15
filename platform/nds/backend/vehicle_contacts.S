// CPhysical and CAutomobile contact queries. ARM946E-S.
.syntax unified
.arm
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// World Q24 positions, inclusive per-axis limit, local Q24 delta.
// Reject a difference that cannot be sign-extended from a single word.
begin vehPairDelta
    push    {r4-r8,lr}
    mov     ip, #3
    rsb     lr, r2, #0
1:
    ldmia   r0!, {r4,r5}
    ldmia   r1!, {r6,r7}
    subs    r8, r4, r6
    sbc     r5, r5, r7
    cmp     r5, r8, asr #31
    bne     2f
    cmp     r8, lr
    blt     2f
    cmp     r8, r2
    bgt     2f
    str     r8, [r3], #4
    subs    ip, ip, #1
    bne     1b
    mov     r0, #1
    pop     {r4-r8,pc}
2:
    mov     r0, #0
    pop     {r4-r8,pc}
.size vehPairDelta, .-vehPairDelta

// base centre, radius (including any margin), rotated centres, radii,
// count. Return the first index or count. Compare full Q48 squares.
.macro scan name, inclusive
begin \name
    push    {r4-r11,lr}
    ldr     lr, [sp,#36]
    ldmia   r0, {r4-r6}
    mov     r0, #0
1:
    cmp     r0, lr
    bhs     2f
    ldmia   r2!, {r7-r9}
    ldr     ip, [r3], #4
    sub     r7, r4, r7
    sub     r8, r5, r8
    sub     r9, r6, r9
    add     ip, ip, r1
    smull   r10, r11, r7, r7
    smlal   r10, r11, r8, r8
    smlal   r10, r11, r9, r9
    smull   r7, r8, ip, ip
    cmp     r11, r8
    cmpeq   r10, r7
.if \inclusive
    bls     2f
.else
    blo     2f
.endif
    add     r0, r0, #1
    b       1b
2:
    pop     {r4-r11,pc}
.size \name, .-\name
.endm
scan vehSphereTouch, 1
scan vehSphereOverlap, 0

// Ray start, end, cached point, Q12 normal, int64_t terms[2].
// Gate by horizontal Manhattan distance before computing either dot.
begin vehWheelPlane
    push    {r4-r11,lr}
    ldr     r4, [r0]
    ldr     r5, [r0,#4]
    ldr     r6, [r2]
    ldr     r7, [r2,#4]
    subs    r6, r6, r4
    rsbmi   r6, r6, #0
    subs    r7, r7, r5
    rsbmi   r7, r7, #0
    add     r6, r6, r7
    cmp     r6, #192
    bhs     2f
    mov     r8, #0
    mov     r9, #0
    mov     r10, #0
    mov     r11, #0
    mov     lr, #3
1:
    ldr     r4, [r0], #4
    ldr     r5, [r1], #4
    ldr     r6, [r2], #4
    ldrsh   r7, [r3], #2
    sub     r5, r5, r4
    sub     r6, r6, r4
    smlal   r8, r9, r6, r7
    smlal   r10, r11, r5, r7
    subs    lr, lr, #1
    bne     1b
    ldr     ip, [sp,#36]
    stmia   ip, {r8-r11}
    mov     r0, #1
    pop     {r4-r11,pc}
2:
    mov     r0, #0
    pop     {r4-r11,pc}
.size vehWheelPlane, .-vehWheelPlane

// Wheel contact relative to the car. t is Q16, so shifting by 16
// is identical to the original Q24 product with (t << 8).
begin vehWheelContact
    push    {r4-r7,lr}
    mov     ip, #3
1:
    ldr     r4, [r0], #4
    ldr     r5, [r1], #4
    sub     r5, r5, r4
    smull   r6, r7, r5, r2
    add     r4, r4, r6, lsr #16
    add     r4, r4, r7, lsl #16
    str     r4, [r3], #4
    subs    ip, ip, #1
    bne     1b
    pop     {r4-r7,pc}
.size vehWheelContact, .-vehWheelContact
