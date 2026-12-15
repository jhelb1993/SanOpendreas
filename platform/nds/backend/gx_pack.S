// GX command lists in ordinary RAM. Offset checks live in gxlist.cpp.
// r4 buffer, r5 capacity, r6 used words, r7 header index, r8 occupied slots.
.syntax unified
.arm
.macro start name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
    ldrb    ip, [r0, #20]
    cmp     ip, #0
    bxne    lr
    push    {r4-r8,lr}
    ldmia   r0, {r4-r8}
.endm
.macro finish name
    add     ip, r0, #8
    stmia   ip, {r6-r8}
    pop     {r4-r8,pc}
9:
    mov     ip, #1
    strb    ip, [r0, #20]
    pop     {r4-r8,pc}
.size \name, .-\name
.endm

// Reserve a new header only when all four previous command slots are full.
.macro command name, words
start \name
    cmp     r8, #4
    addeq   ip, r6, #(\words + 1)
    addne   ip, r6, #\words
    cmp     ip, r5
    bhi     9f
    cmp     r8, #4
    moveq   r7, r6
    addeq   r6, r6, #1
    moveq   r8, #0
    moveq   lr, #0
    ldrne   lr, [r4, r7, lsl #2]
    lsl     ip, r8, #3
    orr     lr, lr, r1, lsl ip
    str     lr, [r4, r7, lsl #2]
    add     ip, r4, r6, lsl #2
.if \words == 2
    stmia   ip, {r2,r3}
.else
    str     r2, [ip]
.endif
    add     r6, r6, #\words
    add     r8, r8, #1
finish \name
.endm
command gxCommand1, 1
command gxCommand2, 2

// TEXCOORD, then a full vertex or a short XY/XZ/YZ command.
// Slot three splits the pair across two headers.
.macro textured name, words
start \name
    cmp     r8, #3
    addlo   ip, r6, #\words
    addhs   ip, r6, #(\words + 1)
    cmp     ip, r5
    bhi     9f
    cmp     r8, #3
    beq     2f
.if \words == 3
    mov     ip, #0x2300
.else
    lsl     ip, r3, #8
.endif
    orr     ip, ip, #0x22
    cmp     r8, #4
    moveq   r7, r6
    addeq   r6, r6, #1
    moveq   r8, #0
    moveq   lr, #0
    ldrne   lr, [r4, r7, lsl #2]
    lsl     r5, r8, #3
    orr     lr, lr, ip, lsl r5
    str     lr, [r4, r7, lsl #2]
    add     ip, r4, r6, lsl #2
.if \words == 3
    stmia   ip, {r1-r3}
.else
    stmia   ip, {r1,r2}
.endif
    add     r6, r6, #\words
    add     r8, r8, #2
    b       3f
2:
    ldr     lr, [r4, r7, lsl #2]
    orr     lr, lr, #0x22000000
    str     lr, [r4, r7, lsl #2]
    add     ip, r4, r6, lsl #2
    str     r1, [ip], #4
.if \words == 3
    mov     r1, #0x23
.else
    mov     r1, r3
.endif
    stmia   ip, {r1-r\words}
    add     r7, r6, #1
    add     r6, r6, #(\words + 1)
    mov     r8, #1
3:
finish \name
.endm
textured gxTexturedVertex, 3
textured gxTexturedShort, 2

// Previous packed XY and zero-extended Z (0x10000 marks a fresh list),
// current XY, current Z. Return packed parameter and opcode in r0:r1.
.section .itcm.text.gxSkinEncode,"ax",%progbits
.balign 4
.global gxSkinEncode
.type gxSkinEncode,%function
gxSkinEncode:
    ldmia   r0, {r3,ip}
    stmia   r0, {r1,r2}
    mov     r0, r1
    cmp     ip, #65536
    movhs   r1, #0x23
    bxhs    lr
    cmp     ip, r2
    moveq   r1, #0x25
    bxeq    lr
    eor     r1, r3, r0
    cmp     r1, #65536
    blo     1f
    lsls    r1, r1, #16
    bne     2f
    lsr     r0, r0, #16
    orr     r0, r0, r2, lsl #16
    mov     r1, #0x27
    bx      lr
1:
    lsl     r0, r0, #16
    lsr     r0, r0, #16
    orr     r0, r0, r2, lsl #16
    mov     r1, #0x26
    bx      lr
2:
    // All axes changed. VTX_10 is exact only on the 64-unit grid.
    orr     r1, r0, r0, lsr #16
    orr     r1, r1, r2
    tst     r1, #63
    bne     3f
    lsr     r1, r0, #22
    lsl     r0, r0, #16
    lsr     r0, r0, #22
    orr     r0, r0, r1, lsl #10
    orr     r0, r0, r2, lsl #14
    mov     r1, #0x24
    bx      lr
3:
    // VTX_DIFF uses signed 10-bit deltas in the same units as VTX_16.
    // Sign extend each coordinate before subtracting across zero.
    lsl     r2, r2, #16
    lsl     ip, ip, #16
    asr     r2, r2, #16
    sub     r2, r2, ip, asr #16
    add     r1, r2, #512
    cmp     r1, #1024
    bhs     4f
    asr     ip, r0, #16
    sub     ip, ip, r3, asr #16
    add     r1, ip, #512
    cmp     r1, #1024
    bhs     4f
    lsl     r1, r0, #16
    lsl     r3, r3, #16
    asr     r1, r1, #16
    sub     r1, r1, r3, asr #16
    add     r3, r1, #512
    cmp     r3, #1024
    bhs     4f
    mov     r3, #1024
    sub     r3, r3, #1
    and     r0, r1, r3
    and     ip, ip, r3
    and     r2, r2, r3
    orr     r0, r0, ip, lsl #10
    orr     r0, r0, r2, lsl #20
    mov     r1, #0x28
    bx      lr
4:
    mov     r1, #0x23
    bx      lr
.size gxSkinEncode, .-gxSkinEncode

// r0 list (word count followed by FIFO data), r1 optional next ListBlock,
// r2 DMA0 register base, r3 libnds DMA_FIFO flags. Preserve synchronous
// completion: callers may restore a matrix or reuse memory immediately.
.section .text.gxSubmitLists,"ax",%progbits
.balign 4
.global gxSubmitLists
.type gxSubmitLists,%function
gxSubmitLists:
    push    {r4,lr}
    ldr     r4, =0x04000400
1:
    ldr     ip, [r0],#4
    cmp     ip, #0
    beq     4f
    orr     ip, ip, r3
    // FIFO transfers must not overlap any other DMA channel.
2:
.irp offset,8,20,32,44
    ldr     lr, [r2,#\offset]
    tst     lr, #0x80000000
    bne     2b
.endr
    str     r0, [r2]
    str     r4, [r2,#4]
    str     ip, [r2,#8]
3:
    ldr     lr, [r2,#8]
    tst     lr, #0x80000000
    bne     3b
4:
    cmp     r1, #0
    popeq   {r4,pc}
    add     r0, r1, #4
    ldr     r1, [r1]
    b       1b
.size gxSubmitLists, .-gxSubmitLists
.ltorg

// RAM matrix to one GX port. Load in groups, never increment the port.
.section .text.gxMultiply43,"ax",%progbits
.balign 4
.global gxMultiply43
.type gxMultiply43,%function
gxMultiply43:
.rept 4
    ldmia   r1!, {r2,r3,ip}
    str     r2, [r0]
    str     r3, [r0]
    str     ip, [r0]
.endr
    bx      lr
.size gxMultiply43, .-gxMultiply43

// Emit the model-axis matrix directly, without a temporary s32[9].
// r0 port, r1 axis, r2 sine, r3 cosine.
.section .text.gxAxisRotation,"ax",%progbits
.balign 4
.global gxAxisRotation
.type gxAxisRotation,%function
gxAxisRotation:
    cmp     r1, #1
    mov     r1, #0
    mov     ip, #4096
    blt     1f
    beq     2f
    str     r3, [r0]
    str     r2, [r0]
    str     r1, [r0]
    rsb     r2, r2, #0
    str     r2, [r0]
    str     r3, [r0]
    str     r1, [r0]
    str     r1, [r0]
    str     r1, [r0]
    str     ip, [r0]
    bx      lr
1:
    str     ip, [r0]
    str     r1, [r0]
    str     r1, [r0]
    str     r1, [r0]
    str     r3, [r0]
    str     r2, [r0]
    str     r1, [r0]
    rsb     r2, r2, #0
    str     r2, [r0]
    str     r3, [r0]
    bx      lr
2:
    str     r3, [r0]
    str     r1, [r0]
    rsb     r2, r2, #0
    str     r2, [r0]
    str     r1, [r0]
    str     ip, [r0]
    str     r1, [r0]
    rsb     r2, r2, #0
    str     r2, [r0]
    str     r1, [r0]
    str     r3, [r0]
    bx      lr
.size gxAxisRotation, .-gxAxisRotation
