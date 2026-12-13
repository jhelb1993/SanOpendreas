// ARM946E-S. One horizontal run of RGB15 texels, Q12 coordinates.
// r0 = destination, r1 = count, r2/r3 = U/V, stack = dU,dV,tile table,sea.
// The two entry points specialize the tile width. Pixels start at offset 0.
.syntax unified
.arm
.section .itcm.text.radarRow, "ax", %progbits
.balign 4
.macro radarRow name, shift
.global \name
.type \name, %function
\name:
    cmp     r1, #0
    bxle    lr
    push    {r4-r11, lr}
    add     ip, sp, #36
    ldmia   ip, {r4-r7}
1:
    asr     r8, r2, #(12 + \shift)
    asr     r9, r3, #(12 + \shift)
    cmp     r8, #12
    cmplo   r9, #12
    addlo   ip, r9, r9, lsl #1
    addlo   ip, r8, ip, lsl #2
    ldrlo   r10, [r6, ip, lsl #2]
    movhs   r10, #0
    lsl     r8, r8, #(12 + \shift)
    lsl     r9, r9, #(12 + \shift)
    sub     r2, r2, r8
    sub     r3, r3, r9
    cmp     r10, #0
    beq     3f
2:
    // Byte address of the row plus the texel's halfword offset.
    lsr     ip, r3, #12
    lsr     lr, r2, #12
    add     ip, r10, ip, lsl #(1 + \shift)
    add     r2, r2, r4
    lsl     lr, lr, #1
    ldrh    r11, [ip, lr]
    add     r3, r3, r5
    orr     ip, r2, r3
    strh    r11, [r0], #2
    subs    r1, r1, #1
    popeq   {r4-r11, pc}
    cmp     ip, #(1 << (12 + \shift))
    blo     2b
    b       4f
3:
    strh    r7, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    subs    r1, r1, #1
    popeq   {r4-r11, pc}
    orr     ip, r2, r3
    cmp     ip, #(1 << (12 + \shift))
    blo     3b
4:
    // Either coordinate left the tile, including unsigned underflow.
    add     r2, r2, r8
    add     r3, r3, r9
    b       1b
.size \name, .-\name
.endm

radarRow radarRow32, 5
radarRow radarRow64, 6
