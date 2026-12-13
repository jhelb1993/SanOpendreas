// ARM946E-S, AAPCS. Affine 4x3, row vectors, signed 20.12.
// r0 = local, r1 = parent, r2 = output (distinct from both inputs).
.syntax unified
.arm
.section .itcm.text.animMatMul, "ax", %progbits
.balign 4
.global animMatMul
.type animMatMul, %function

// Keep the local row in r3-r5 across all three columns. Shift each
// 64-bit product separately, just like mulf32. Accumulating before
// shifting would carry fractional bits into the result.
.macro column offset
    ldr     r6, [r1, #\offset]
    ldr     r7, [r1, #(12 + \offset)]
    smull   r9, r10, r3, r6
    ldr     r6, [r1, #(24 + \offset)]
    smull   r11, r12, r4, r7
    lsr     r9, r9, #12
    orr     r9, r9, r10, lsl #20
    smull   r7, lr, r5, r6
    add     r9, r9, r11, lsr #12
    add     r9, r9, r12, lsl #20
    add     r9, r9, r7, lsr #12
    add     r9, r9, lr, lsl #20
    ldreq   r6, [r1, #(36 + \offset)]
    addeq   r9, r9, r6
    str     r9, [r2], #4
.endm

animMatMul:
    push    {r4-r11, lr}
    mov     r8, #4
1:
    ldmia   r0!, {r3-r5}
    subs    r8, r8, #1      // Z stays set on translation row only
    column  0
    column  4
    column  8
    bne     1b
    pop     {r4-r11, pc}
.size animMatMul, .-animMatMul
