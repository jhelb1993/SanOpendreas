.syntax unified
.arm

// Compute the light multipliers once per batch. Patch RAM only, returning
// a bit per modified word for the caller's D-cache flush before FIFO DMA.
.section .text.gxTintWords,"ax",%progbits
.balign 4
.global gxTintWords
.type gxTintWords,%function
gxTintWords:
    cmp     r2, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r11,lr}
    and     r4, r3, #31
    lsr     r5, r3, #5
    and     r5, r5, #31
    lsr     r6, r3, #10
    and     r6, r6, #31
    add     r4, r4, #1
    add     r5, r5, #1
    add     r6, r6, #1
    mov     r7, #0
    mov     r8, #1
1:
    ldrh    r3, [r1], #2
    ldr     r9, [r0], #4
    and     ip, r3, #31
    mul     r10, ip, r4
    lsr     ip, r3, #5
    and     ip, ip, #31
    mul     r11, ip, r5
    lsr     ip, r3, #10
    and     ip, ip, #31
    mul     lr, ip, r6
    and     r11, r11, #0x3e0
    orr     r11, r11, r10, lsr #5
    and     lr, lr, #0x3e0
    orr     r11, r11, lr, lsl #5
    ldr     ip, [r9]
    cmp     ip, r11
    strne   r11, [r9]
    orrne   r7, r7, r8
    lsl     r8, r8, #1
    subs    r2, r2, #1
    bne     1b
    mov     r0, r7
    pop     {r4-r11,pc}
.size gxTintWords, .-gxTintWords

// CVehicleModelInfo. Patch kind 1..4 selects paint. Other kinds use
// the light colour. DIF_AMB contains diffuse and 5/8 ambient RGB555.
.section .text.gxPaintWords,"ax",%progbits
.balign 4
.global gxPaintWords
.type gxPaintWords,%function
gxPaintWords:
    cmp     r3, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldr     r4, [sp, #36]
    mov     r5, #0
    mov     r6, #1
1:
    ldrb    ip, [r2], #1
    ldrh    r7, [r1], #2
    sub     ip, ip, #1
    cmp     ip, #4
    movhs   ip, #4
    add     ip, r4, ip, lsl #1
    ldrh    r8, [ip]
    and     r9, r8, #31
    and     r10, r8, #0x3e0
    and     r11, r8, #0x7c00
    add     r9, r9, r9, lsl #2
    add     r10, r10, r10, lsl #2
    add     r11, r11, r11, lsl #2
    and     r10, r10, #0x1f00
    and     r11, r11, #0x3e000
    orr     r9, r10, r9
    orr     r9, r9, r11
    lsr     r9, r9, #3
    orr     r8, r8, r9, lsl #16
    ldr     ip, [r0, r7, lsl #2]
    cmp     ip, r8
    strne   r8, [r0, r7, lsl #2]
    orrne   r5, r5, r6
    lsl     r6, r6, #1
    subs    r3, r3, #1
    bne     1b
    mov     r0, r5
    pop     {r4-r11,pc}
.size gxPaintWords, .-gxPaintWords

// Vehicle glows, smoke, flames and headlight pools. Each vertex uses
// the same three port writes as glTexCoord2t16 and glVertex3v16.
// The corner array is only halfword aligned.
.section .text.gxSpriteQuad,"ax",%progbits
.balign 4
.global gxSpriteQuad
.type gxSpriteQuad,%function
gxSpriteQuad:
    push    {r4-r6,lr}
    lsl     r2, r2, #16
    lsr     r2, r2, #16
    lsl     r3, r3, #16
    orr     ip, r2, r3
    mov     lr, #0
.irp uv,r3,ip,r2,lr
    ldrh    r4, [r1], #2
    ldrh    r5, [r1], #2
    ldrsh   r6, [r1], #2
    str     \uv, [r0]
    orr     r4, r4, r5, lsl #16
    str     r4, [r0, #4]
    str     r6, [r0, #4]
.endr
    pop     {r4-r6,pc}
.size gxSpriteQuad, .-gxSpriteQuad

// Flat, centrally symmetric ground quad. A and B contain x | z << 16.
// Write A, B, -A, -B to the same ports as gxSpriteQuad without a
// temporary corner array. Sign-extend Z after negating to handle -32768.
.section .text.gxGroundQuad,"ax",%progbits
.balign 4
.global gxGroundQuad
.type gxGroundQuad,%function
gxGroundQuad:
    push    {r4-r6,lr}
    lsr     r6, r3, #16
    lsl     r6, r6, #16
.macro ground_first point,uv,opposite
    lsl     ip, \point, #16
    lsr     ip, ip, #16
    asr     lr, \point, #16
    str     \uv, [r0]
    str     ip, [r0,#4]
    str     lr, [r0,#4]
    // Subtract the packed word from x to obtain -z in the high half.
    rsb     \point, \point, ip
    rsb     \opposite, ip, #0
    asr     \point, \point, #16
    lsl     \opposite, \opposite, #16
    lsr     \opposite, \opposite, #16
.endm
    ground_first r1,r6,r4
    ground_first r2,r3,r5
    sub     r3, r3, r6
    mov     r6, #0
    str     r3, [r0]
    str     r4, [r0,#4]
    str     r1, [r0,#4]
    str     r6, [r0]
    str     r5, [r0,#4]
    str     r2, [r0,#4]
    pop     {r4-r6,pc}
.size gxGroundQuad, .-gxGroundQuad
