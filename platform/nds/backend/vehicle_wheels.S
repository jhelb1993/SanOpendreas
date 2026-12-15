// CAutomobile suspension and CVehicle::ProcessWheel, Q8.24, ARM946E-S.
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
.ltorg
.size \name, .-\name
.endm

// Shift after every product, including negative values.
.macro qmul dst,a,b,lo,hi
    smull   \lo, \hi, \a, \b
    lsr     \dst, \lo, #24
    orr     \dst, \dst, \hi, lsl #8
.endm

// Project onto a wheel axis, with a single shift after all three terms.
// Contact speed (or suspension normal) is in r4-r6.
.macro project axis,dst
    ldmia   \axis, {r7-r9}
    smull   ip, lr, r7, r4
    smlal   ip, lr, r8, r5
    smlal   ip, lr, r9, r6
    lsr     \dst, ip, #24
    orr     \dst, \dst, lr, lsl #8
.endm

// down, normal, stress, spring force, bias, output impulse. Return the
// unmodified spring limit for the damping pass. Flip before scaling.
begin vehSpringImpulse
    push    {r4-r9,lr}
    ldmia   r1, {r4-r6}
    project r0,r0
    cmp     r0, #0
    rsbgt   r4, r4, #0
    rsbgt   r5, r5, #0
    rsbgt   r6, r6, #0
    ldr     r7, =13981013            // TS
    ldr     r8, [sp,#28]
    ldr     r9, =268435              // F(0.016)
    qmul    r2,r2,r7,ip,lr
    qmul    r2,r2,r3,ip,lr
    qmul    r2,r2,r8,ip,lr
    qmul    r0,r2,r9,ip,lr
    ldr     r1, [sp,#32]
    qmul    r4,r4,r0,ip,lr
    qmul    r5,r5,r0,ip,lr
    qmul    r6,r6,r0,ip,lr
    stmia   r1, {r4-r6}
    pop     {r4-r9,pc}
end vehSpringImpulse

// AxleGrip, surface limit, compression, burst. Apply the 2.0 cap before
// burst loss, then the axle bias and the simulation timestep.
begin vehTyreGrip
    push    {r4-r6,lr}
    ldmia   r0, {r4-r6}
    qmul    r2,r5,r2,ip,lr
    cmp     r2, #0x02000000
    movgt   r2, #0x02000000
    qmul    r1,r1,r4,ip,lr
    qmul    r1,r1,r2,ip,lr
    cmp     r3, #0
    beq     1f
    ldr     r4, =6710886             // F(0.4)
    qmul    r1,r1,r4,ip,lr
1:
    ldr     r4, =13981013
    qmul    r1,r1,r6,ip,lr
    qmul    r0,r1,r4,ip,lr
    pop     {r4-r6,pc}
end vehTyreGrip

// wf, wr, contact velocity, WheelDemand. Returns true for a locked wheel.
// The response uses signed integer division toward zero, unlike Q24 mul.
begin vehWheelDemand
    push    {r4-r9,lr}
    ldmia   r2, {r4-r6}
    project r0,r0
    project r1,r1
    str     r0, [r3,#16]             // original forward speed
    ldmia   r3, {r4-r7}              // drive thrust, brake, adhesion, contacts
    mov     r2, r0
    cmp     r7, #3
    beq     .Lthird
    cmp     r7, #2
    blo     .Lnegate                 // zero contacts also uses one
    moveq   r7, #1
    movhi   r7, #2
    mov     ip, #1
    lsl     ip, ip, r7
    sub     ip, ip, #1
    cmp     r0, #0
    addlt   r0, r0, ip
    cmp     r1, #0
    addlt   r1, r1, ip
    asr     r0, r0, r7
    asr     r1, r1, r7
    b       .Lnegate
.Lthird:
    ldr     r7, =0x55555556
    smull   ip, lr, r7, r0
    add     r0, lr, r0, lsr #31
    smull   ip, lr, r7, r1
    add     r1, lr, r1, lsr #31
.Lnegate:
    rsb     r0, r0, #0
    rsb     r1, r1, #0
    mov     r7, #0
    cmp     r4, #0
    beq     .Lbrake
    mov     r0, r4
    rsb     ip, r6, #0
    cmp     r1, ip
    movlt   r1, ip
    blt     .Ldone
    cmp     r1, r6
    movgt   r1, r6
    b       .Ldone
.Lbrake:
    cmp     r2, #0
    beq     .Ldone
    cmp     r5, r6
    bgt     .Llock
    rsb     ip, r5, #0
    cmp     r0, ip
    movlt   r0, ip
    blt     .Ldone
    cmp     r0, r5
    movgt   r0, r5
    b       .Ldone
.Llock:
    ldr     ip, =83886               // F(0.005)
    cmp     r2, #0
    rsblt   r2, r2, #0
    cmp     r2, ip
    movgt   r7, #1
.Ldone:
    str     r0, [r3,#20]
    str     r1, [r3,#24]
    mov     r0, r7
    pop     {r4-r9,pc}
end vehWheelDemand
