// ARM946E-S. Fuse the near-unit path of normalize() with quatToMat().
// r0 = signed 20.12 quaternion, r1 = nine row-major rotation entries.
.syntax unified
.arm
.section .itcm.text.animRotation, "ax", %progbits
.balign 4
.global animRotation
.type animRotation, %function
animRotation:
    push    {r4-r8, lr}
    ldmia   r0, {r2-r5}

    // Only use SMULBB when all components fit signed halfwords.
    .irp v, r2,r3,r4,r5
    mov     r6, \v, asr #15
    cmp     r6, \v, asr #31
    bne     .Lwide
    .endr
    smulbb  r6, r2, r2
    smulbb  r7, r3, r3
    smulbb  r8, r4, r4
    smulbb  ip, r5, r5
    lsr     r6, r6, #12
    add     r6, r6, r7, lsr #12
    add     r6, r6, r8, lsr #12
    add     r6, r6, ip, lsr #12
    mov     r7, #0xcc0
    add     r7, r7, #13
    cmp     r6, r7              // d2 <= 3277
    bls     .Lwide
    cmp     r6, #5120
    bhs     .Lwide

    // Two Newton steps. Keep the original truncation after each product.
    rsb     r7, r6, #12288
    lsr     r7, r7, #1
    smulbb  r8, r7, r7
    lsr     r8, r8, #12
    smulbb  r8, r6, r8
    mov     r6, #12288
    sub     r8, r6, r8, lsr #12
    lsr     r8, r8, #1
    smulbb  r7, r7, r8
    lsr     r7, r7, #12
    .irp v, r2,r3,r4,r5
    smulbb  \v, \v, r7
    asr     \v, \v, #12
    .endr

    // 2*a*b >> 12 == a*b >> 11. Near-unit components stay below 8192.
    smulbb  r6, r2, r2
    smulbb  r7, r3, r3
    smulbb  r8, r4, r4
    mov     r0, #4096
    sub     ip, r0, r7, lsr #11
    sub     lr, ip, r8, lsr #11
    str     lr, [r1]
    sub     ip, ip, r6, lsr #11
    str     ip, [r1, #32]
    sub     r0, r0, r6, lsr #11
    sub     r0, r0, r8, lsr #11
    str     r0, [r1, #16]

.macro pair a, b, c, plus, minus
    smulbb  r6, \a, \b
    smulbb  r7, r5, \c
    asr     r6, r6, #11
    add     r8, r6, r7, asr #11
    sub     ip, r6, r7, asr #11
    str     r8, [r1, #\plus]
    str     ip, [r1, #\minus]
.endm
    pair    r2, r3, r4, 4, 12
    pair    r2, r4, r3, 24, 8
    pair    r3, r4, r2, 20, 28
    pop     {r4-r8, pc}

.Lwide:
    pop     {r4-r8, lr}
    b       animRotationCpp
.size animRotation, .-animRotation
