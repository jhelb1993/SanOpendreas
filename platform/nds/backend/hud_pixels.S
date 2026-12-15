.syntax unified
.arm
// The software framebuffer has 256 halfwords per scanline. Never touch VRAM.
.section .text.hudFill16,"ax",%progbits
.global hudFill16
.type hudFill16,%function
hudFill16:
    push    {r4-r6,lr}
    orr     r3, r3, r3, lsl #16
    mov     r4, r3
    mov     r5, r3
    mov     r6, r3
1:  mov     r12, r1
    mov     lr, r0
    tst     lr, #2
    strhne  r3, [lr], #2
    subne   r12, r12, #1
2:  cmp     r12, #8
    stmiahs lr!, {r3-r6}
    subhs   r12, r12, #8
    bhi     2b
    tst     r12, #4
    stmiane lr!, {r3,r4}
    tst     r12, #2
    strne   r3, [lr], #4
    tst     r12, #1
    strhne  r3, [lr]
    add     r0, r0, #512
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r6,pc}
.size hudFill16,.-hudFill16

// RGB555 interpolation at full 8-bit coverage. Red and blue occupy
// independent 16-bit lanes. Green retains its original five-bit offset.
// r4 = source, r5 = alpha (1..254), r12 = destination, r7 = 0x001f001f.
.macro blend
    ldrh    r8, [r0]
    rsb     r9, r5, #256
    and     r10, r4, #0x7c00
    and     r11, r8, #0x7c00
    and     r12, r4, #31
    and     lr, r8, #31
    orr     r10, r12, r10, lsl #6
    orr     r11, lr, r11, lsl #6
    mul     r12, r10, r5
    and     r10, r4, #0x3e0
    mla     r12, r11, r9, r12
    and     r11, r8, #0x3e0
    mul     r8, r10, r5
    and     r12, r7, r12, lsr #8
    mla     r8, r11, r9, r8
    orr     r12, r12, r12, lsr #6
    and     r8, r8, #0x3e000
    orr     r12, r12, r8, lsr #8
    orr     r12, r12, #0x8000
.endm
.macro lanes
    mov     r7, #31
    orr     r7, r7, r7, lsl #16
.endm

.section .text.hudBlend16,"ax",%progbits
.global hudBlend16
.type hudBlend16,%function
hudBlend16:
    push    {r4-r12,lr}
    ldr     r5, [sp,#40]
    mov     r4, r3
    lanes
1:  mov     r3, r1
2:  blend
    subs    r3, r3, #1
    strh    r12, [r0], #2
    bne     2b
    add     r0, r0, #512
    sub     r0, r0, r1, lsl #1
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r12,pc}
.size hudBlend16,.-hudBlend16

.section .text.hudMask16,"ax",%progbits
.global hudMask16
.type hudMask16,%function
hudMask16:
    push    {r4-r12,lr}
    ldr     r4, [sp,#44]
    lanes
1:  push    {r0-r2}
2:  ldrb    r8, [r1], #1
    cmp     r8, #0
    beq     3f
    ldr     r9, [sp,#60]
    mul     r5, r8, r9
    lsrs    r5, r5, #8
    beq     3f
    blend
    strh    r12, [r0]
3:  add     r0, r0, #2
    subs    r2, r2, #1
    bne     2b
    pop     {r0-r2}
    ldr     r8, [sp,#40]
    add     r0, r0, #512
    add     r1, r1, r8
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r12,pc}
.size hudMask16,.-hudMask16

// Both callers clip once per row. Opaque pixels bypass the destination read.
.macro sprite name, scaled
.section .text.\name,"ax",%progbits
.global \name
.type \name,%function
\name:
    push    {r4-r12,lr}
    lanes
.if \scaled
    ldr     r6, [sp,#40]
.endif
1:
.if \scaled
    lsr     r8, r6, #16
    ldrb    r5, [r2,r8]
    lsl     r8, r8, #1
    ldrh    r4, [r1,r8]
.else
    ldrb    r5, [r2], #1
    ldrh    r4, [r1], #2
.endif
    cmp     r5, #255
    strheq  r4, [r0]
    beq     2f
    cmp     r5, #0
    beq     2f
    blend
    strh    r12, [r0]
2:
.if \scaled
    ldr     r8, [sp,#44]
    add     r6, r6, r8
.endif
    add     r0, r0, #2
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r12,pc}
.size \name,.-\name
.endm
sprite hudBlit16, 0
sprite hudScale16, 1
