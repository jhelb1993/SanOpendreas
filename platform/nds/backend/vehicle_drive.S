// CAutomobile::ProcessControlInputs and cTransmission, ARM946E-S.
// All fixed-point products are signed Q8.24, rounded down individually.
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
.macro mul24 dst,a,b
    smull   ip, lr, \a, \b
    lsr     \dst, ip, #24
    orr     \dst, \dst, lr, lsl #8
.endm

// current, target, forward speed, model lock -> raw input and angle.
// Preserve the quicker return through centre on a change of direction.
begin vehCarSteer
    push    {r4-r6,lr}
    cmp     r2, #0
    rsblt   r2, r2, #0
    cmp     r1, #0
    beq     .Lreturn
    cmp     r0, #0
    eorsne  r4, r0, r1
    bmi     .Lreturn
    mov     r4, #0x200000
    subs    r5, r2, #0x400000
    ble     .Lramp
    cmp     r5, #0x800000
    movgt   r5, #0x800000
    ldr     r6, =1677722            // F(.10)
    mul24   r5,r5,r6
    sub     r4, r4, r5
    b       .Lramp
.Lreturn:
    ldr     r4, =3355443            // F(.20)
.Lramp:
    sub     r1, r1, r0
    cmp     r1, r4
    movgt   r1, r4
    cmn     r1, r4
    rsblt   r1, r4, #0
    add     r0, r0, r1
    cmp     r0, #0x1000000
    movgt   r0, #0x1000000
    cmn     r0, #0x1000000
    movlt   r0, #-0x1000000
    // Low-speed steering boost fades between 45 and 90 km/h.
    rsbs    r2, r2, #0x800000
    ble     .Langle
    cmp     r2, #0x400000
    movgt   r2, #0x400000
    ldr     r4, =13421773           // F(.8)
    ldr     r5, =10066330           // F(.6)
    mul24   r2,r2,r4
    cmp     r3, r5
    movlt   r5, r3
    mul24   r2,r2,r5
    add     r3, r3, r2
.Langle:
    mul24   r1,r3,r0
    pop     {r4-r6,pc}
end vehCarSteer

// Apply the steering rotation in place. Do not fuse products before
// shifting: rounding a combined dot product changes tyre forces.
begin vehSteerAxes
    push    {r4-r7,lr}
.irp offset,0,4,8
    ldr     r4, [r0,#\offset]
    ldr     r5, [r1,#\offset]
    mul24   r6,r4,r3
    mul24   r7,r5,r2
    sub     r6, r6, r7
    str     r6, [r0,#\offset]
    mul24   r6,r4,r2
    mul24   r7,r5,r3
    add     r6, r6, r7
    str     r6, [r1,#\offset]
.endr
    pop     {r4-r7,pc}
end vehSteerAxes

// Gear table, current gear, gas, speed, number of forward gears.
// Like the original bounded loop, retain the last index but suppress
// acceleration (bit 8) if inconsistent thresholds exhaust all 16 shifts.
begin vehSelectGear
    push    {r4-r5,lr}
    ldr     r4, [sp,#12]
    mov     r5, #16
.Lgear:
    add     ip, r0, r1, lsl #4
    ldr     lr, [ip,#4]
    cmp     r3, lr
    ble     .Ldown
    cmp     r1, r4
    bhs     .Lchosen
    cmp     r1, #0
    bne     .Lup
    cmp     r2, #0
    ble     .Lchosen
.Lup:
    add     r1, r1, #1
    b       .Lnext
.Ldown:
    ldr     lr, [ip,#8]
    cmp     r3, lr
    bge     .Lchosen
    cmp     r1, #0
    beq     .Lchosen
    cmp     r1, #1
    bne     .Llower
    cmp     r2, #0
    bge     .Lchosen
.Llower:
    sub     r1, r1, #1
.Lnext:
    subs    r5, r5, #1
    bne     .Lgear
    orr     r1, r1, #256
.Lchosen:
    mov     r0, r1
    pop     {r4-r5,pc}
end vehSelectGear

// Pre-scaled gear acceleration, gas, new speed ratio, inertia pair
// (null when no driven wheel touches the ground), engine inertia.
begin vehDriveAcceleration
    push    {r4-r6,lr}
    ldr     r4, =13981013           // TS
    mul24   r1,r1,r4
    mul24   r0,r0,r1
    cmp     r3, #0
    popeq   {r4-r6,pc}
    ldmia   r3, {r4,r5}
    ldr     r6, [sp,#16]
    sub     r4, r2, r4
    mul24   r4,r4,r6
    rsb     r4, r4, #0x1000000
    ldr     r6, =1677722
    cmp     r4, r6
    movlt   r4, r6
    cmp     r4, #0x1000000
    movgt   r4, #0x1000000
    ldr     r6, =14260634           // F(.85)
    mul24   r5,r5,r6
    rsb     r6, r6, #0x1000000
    mul24   r4,r4,r6
    add     r4, r4, r5
    str     r2, [r3]
    str     r4, [r3,#4]
    mul24   r0,r0,r4
    pop     {r4-r6,pc}
end vehDriveAcceleration
