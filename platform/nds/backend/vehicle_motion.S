// CPhysical Q8.24 vector operations. Positions use signed 64-bit Q24.
.syntax unified
.arm
.macro begin name
.section .itcm.text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm

// Q24 position plus signed local displacement to collision units.
begin vehPositionCu
    push    {r4-r6,lr}
    mov     r3, #3
1:
    ldmia   r0!, {r4,r5}
    ldr     r6, [r1], #4
    adds    r4, r4, r6
    adc     r5, r5, r6, asr #31
    lsr     r4, r4, #17
    orr     r4, r4, r5, lsl #15
    str     r4, [r2], #4
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r6,pc}
end vehPositionCu

// rot scales each axis separately. unrot rounds the complete dot product.
// Single and batched rotations share the unrolled three-column kernel.
begin vehRotate
    mov     r3, #1
    b       .Lrotate
end vehRotate
begin vehRotateMany
    cmp     r3, #0
    bxeq    lr
.Lrotate:
    push    {r4-r10,lr}
1:
    ldmia   r1!, {r4-r6}
.irp k,0,4,8
    ldr     r7, [r0,#\k]
    ldr     r8, [r0,#(12+\k)]
    smull   r9, r10, r7, r4
    ldr     r7, [r0,#(24+\k)]
    lsr     ip, r9, #24
    orr     ip, ip, r10, lsl #8
    smull   r9, r10, r8, r5
    add     ip, ip, r9, lsr #24
    add     ip, ip, r10, lsl #8
    smull   r9, r10, r7, r6
    add     ip, ip, r9, lsr #24
    add     ip, ip, r10, lsl #8
    str     ip, [r2], #4
.endr
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r10,pc}
end vehRotateMany

// CAutomobile suspension segment. Compute right*x + forward*y once
// per component. The two up*z products must still round independently.
// r0 axes, r1 signed 64-bit position, r2 line start, r3 adjusted end Z.
begin vehWheelRay
    push    {r4-r11,lr}
    ldmia   r2, {r4-r6}
    ldr     r7, [sp,#36]
    mov     r2, #3
1:
    ldr     r8, [r0]
    ldr     r9, [r0,#12]
    smull   r10, r11, r8, r4
    ldr     r8, [r0,#24]
    lsr     ip, r10, #24
    orr     ip, ip, r11, lsl #8
    smull   r10, r11, r9, r5
    add     ip, ip, r10, lsr #24
    add     ip, ip, r11, lsl #8
    smull   r10, r11, r8, r6
    add     r9, ip, r10, lsr #24
    add     r9, r9, r11, lsl #8
    smull   r10, r11, r8, r3
    str     r9, [r7]
    add     ip, ip, r10, lsr #24
    add     ip, ip, r11, lsl #8
    str     ip, [r7,#12]
    // Convert (position + displacement) >> 17, preserving low-word
    // carry even when the endpoints straddle a collision unit boundary.
    ldmia   r1!, {r10,r11}
    adds    r8, r10, r9
    adc     lr, r11, r9, asr #31
    lsr     r8, r8, #17
    orr     r8, r8, lr, lsl #15
    str     r8, [r7,#24]
    adds    r10, r10, ip
    adc     r11, r11, ip, asr #31
    lsr     r10, r10, #17
    orr     r10, r10, r11, lsl #15
    str     r10, [r7,#36]
    add     r7, r7, #4
    add     r0, r0, #4
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r11,pc}
end vehWheelRay

begin vehUnrotate
    push    {r4-r11,lr}
    ldmia   r1, {r4-r6}
    mov     r3, #3
1:
    ldmia   r0!, {r7-r9}
    smull   r10, r11, r4, r7
    smlal   r10, r11, r5, r8
    smlal   r10, r11, r6, r9
    lsr     ip, r10, #24
    orr     ip, ip, r11, lsl #8
    str     ip, [r2], #4
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r11,pc}
end vehUnrotate

// Add one component of A x B to the destination. Both products keep
// all 48 fractional bits through the subtraction. r3 is optional kTurn.
.macro component ay,az,by,bz,offset,scale
    smull   r10, r11, \ay, \bz
    smull   ip, lr, \az, \by
    subs    r10, r10, ip
    sbc     r11, r11, lr
    lsr     ip, r10, #24
    orr     ip, ip, r11, lsl #8
.if \scale
    smull   r10, r11, ip, r3
    lsr     ip, r10, #24
    orr     ip, ip, r11, lsl #8
.endif
    ldr     lr, [r0, #\offset]
    add     lr, lr, ip
    str     lr, [r2, #\offset]
.endm
.macro crossAdd scale
    component r5,r6,r8,r9,0,\scale
    component r6,r4,r9,r7,4,\scale
    component r4,r5,r7,r8,8,\scale
.endm

// move + turn x relative contact point.
begin vehSpeedAt
    push    {r4-r11,lr}
    add     ip, r0, #12
    ldmia   ip, {r4-r6}
    ldmia   r1, {r7-r9}
    crossAdd 0
    pop     {r4-r11,pc}
end vehSpeedAt

// r0 points to move for combined impulses, turn for torque only.
// r1 = lever arm, r2 = impulse. Update in place.
.macro impulse name, linear, scale
begin \name
    push    {r4-r11,lr}
    ldmia   r1, {r4-r6}
    ldmia   r2, {r7-r9}
.if \linear
    ldmia   r0, {r1,r2,ip}
    add     r1, r1, r7
    add     r2, r2, r8
    add     ip, ip, r9
    stmia   r0!, {r1,r2,ip}
.endif
    mov     r2, r0
    crossAdd \scale
    pop     {r4-r11,pc}
end \name
.endm
impulse vehApplyForce, 1, 1
impulse vehApplyTurn, 0, 1
impulse vehApplyTurnRaw, 0, 0

// Integrate all three orientation rows before reorthogonalisation.
begin vehTurnAxes
    push    {r4-r11,lr}
    ldmia   r1, {r4-r6}
    mov     r3, #3
1:
    ldmia   r0, {r7-r9}
    mov     r2, r0
    crossAdd 0
    add     r0, r0, #12
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r11,pc}
end vehTurnAxes

// Implicit midpoint rotation for fast spins. For each axis v compute
// v + w x (v + w x v / 2) / (1 + dot(w,w)/4). Keep this rare path in RAM.
.section .text.vehSpinAxes,"ax",%progbits
.balign 4
.global vehSpinAxes
.type vehSpinAxes,%function
vehSpinAxes:
    push    {r4-r11,lr}
    sub     sp, sp, #12
    ldmia   r1, {r4-r6}
    mov     r1, r2
    add     r2, r0, #36
    push    {r1,r2}
1:
    ldmia   r0, {r7-r9}
    add     r2, sp, #8
    mov     r3, #0x800000
    crossAdd 1
    ldmia   r2, {r7-r9}
    mov     r2, r0
    ldr     r3, [sp]
    crossAdd 1
    add     r0, r0, #12
    ldr     r2, [sp, #4]
    cmp     r0, r2
    bne     1b
    add     sp, sp, #20
    pop     {r4-r11,pc}
end vehSpinAxes

// pos += move * step + centre correction. Sign-extend each Q24 addend
// independently, avoiding an intermediate 32-bit sum.
begin vehMovePosition
    push    {r4-r9,lr}
    mov     r4, #3
1:
    ldr     r5, [r1], #4
    ldmia   r0, {r6,r7}
    smull   r8, r9, r5, r3
    ldr     r5, [r2], #4
    lsr     r8, r8, #24
    orr     r8, r8, r9, lsl #8
    adds    r6, r6, r8
    adc     r7, r7, r8, asr #31
    adds    r6, r6, r5
    adc     r7, r7, r5, asr #31
    stmia   r0!, {r6,r7}
    subs    r4, r4, #1
    bne     1b
    pop     {r4-r9,pc}
end vehMovePosition

// Compare squared move and turn magnitudes with their positive Q24
// limits. Reject a moving car before loading the angular velocity.
begin vehBelowLimits
    push    {r4-r9,lr}
.irp limit,r1,r2
    ldmia   r0!, {r4-r6}
    smull   r7, r8, r4, r4
    smlal   r7, r8, r5, r5
    smlal   r7, r8, r6, r6
    smull   r9, ip, \limit, \limit
    cmp     r8, ip
    cmpeq   r7, r9
    bhs     1f
.endr
    mov     r0, #1
    pop     {r4-r9,pc}
1:
    mov     r0, #0
    pop     {r4-r9,pc}
end vehBelowLimits

// Import CPhysical's contiguous pos/right/fwd/up/moveSpeed binary32 fields.
// Align the significand at bit 31. Shift by 134 - exponent for Q24,
// then apply the sign so fractional bits truncate toward zero.
.section .text.vehImportMotion,"ax",%progbits
.balign 4
.global vehImportMotion
.type vehImportMotion,%function
vehImportMotion:
    push    {r4-r7,lr}
    mov     r3, #3
1:
    ldr     r4, [r0], #4
    mov     r5, r4, lsl #1
    mov     r6, r5, lsr #24
    cmp     r6, #166
    bhs     4f
    mov     r5, r5, lsl #7
    orr     r5, r5, #0x80000000
    rsbs    r6, r6, #134
    movge   r5, r5, lsr r6
    movge   r7, #0
    bge     2f
    add     r7, r6, #32
    mov     r7, r5, lsr r7
    rsb     r6, r6, #0
    mov     r5, r5, lsl r6
2:
    cmp     r4, #0
    bpl     3f
    rsbs    r5, r5, #0
    rsc     r7, r7, #0
3:
    stmia   r1!, {r5,r7}
    subs    r3, r3, #1
    bne     1b
    mov     r3, #12
5:
    ldr     r4, [r0], #4
    mov     r5, r4, lsl #1
    mov     r6, r5, lsr #24
    rsbs    r6, r6, #134
    ble     4f
    mov     r5, r5, lsl #7
    orr     r5, r5, #0x80000000
    mov     r5, r5, lsr r6
    cmp     r4, #0
    rsbmi   r5, r5, #0
    str     r5, [r2], #4
    subs    r3, r3, #1
    bne     5b
    mov     r0, #1
    pop     {r4-r7,pc}
4:
    mov     r0, #0
    pop     {r4-r7,pc}
.size vehImportMotion, .-vehImportMotion
