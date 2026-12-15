.syntax unified
.cpu arm946e-s
.arm
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm


// Position (signed 64-bit Q24), move, body radius, output lo[3],hi[3].
// Swept radius includes the one metre margin. Keep carries across 32 bits.
begin vehSweptBounds
    push    {r4-r9,lr}
    ldmia   r1, {r4-r6}
    add     r2, r2, #0x1000000
.irp reg,r4,r5,r6
    cmp     \reg, #0
    sublt   r2, r2, \reg
    addge   r2, r2, \reg
.endr
    mov     ip, #3
1:
    ldmia   r0!, {r4,r5}
    subs    r6, r4, r2
    sbc     r7, r5, #0
    adds    r8, r4, r2
    adc     r9, r5, #0
    lsr     r6, r6, #17
    lsr     r8, r8, #17
    orr     r6, r6, r7, lsl #15
    orr     r8, r8, r9, lsl #15
    str     r8, [r3,#12]
    str     r6, [r3],#4
    subs    ip, ip, #1
    bne     1b
    pop     {r4-r9,pc}
end vehSweptBounds

// CPhysical body contact. Apply displacement before the next sphere query.
// pos, displacement, normal, radius, rel, out push, out contact point.
begin vehBodyCorrection
    push    {r4-r11,lr}
    ldr     r4, [sp,#36]
    ldr     r5, [sp,#40]
    ldr     r6, [sp,#44]
    ldr     r7, =15099494     // F(0.9)
    mov     lr, #3
1:
    ldr     r8, [r1],#4
    ldr     r9, [r2],#4
    smull   r10, r11, r8, r7
    smull   r8, ip, r9, r3
    lsr     r10, r10, #24
    orr     r10, r10, r11, lsl #8
    lsr     r8, r8, #24
    orr     r8, r8, ip, lsl #8
    ldr     r9, [r4],#4
    ldmia   r0, {r11,ip}
    sub     r9, r9, r8
    adds    r11, r11, r10
    adc     ip, ip, r10, asr #31
    sub     r9, r9, r10
    stmia   r0!, {r11,ip}
    str     r10, [r5],#4
    str     r9, [r6],#4
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r11,pc}
end vehBodyCorrection
.ltorg
