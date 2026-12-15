// DGXL v2. The checksum and unpacker consume aligned, size-checked records.
.syntax unified
.cpu arm946e-s
.arm

// r0 words, r1 count, r2 GX_MAGIC ^ model. Each EOR includes the
// five-bit rotate of the previous value, in the original stream order.
.section .text.worldGxChecksum,"ax",%progbits
.balign 4
.global worldGxChecksum
.type worldGxChecksum,%function
worldGxChecksum:
    push    {r4-r9}
1:
    cmp     r1, #8
    blo     2f
    ldmia   r0!, {r3-r9,ip}
.irp word,r3,r4,r5,r6,r7,r8,r9,ip
    eor     r2, \word, r2, ror #27
.endr
    sub     r1, r1, #8
    b       1b
2:
    subs    r1, r1, #1
    ldrhs   ip, [r0],#4
    eorhs   r2, ip, r2, ror #27
    bhi     2b
    mov     r0, r2
    pop     {r4-r9}
    bx      lr
.size worldGxChecksum, .-worldGxChecksum

// r0 output, r1 dictionary followed by indices, r2 word count,
// r3 dictionary size. Check the entire group before reading the dictionary.
// Only the last partial group needs a per-word end test.
.section .text.worldExpandGx,"ax",%progbits
.balign 4
.global worldExpandGx
.type worldExpandGx,%function
.macro unpack group,bits
    mov     lr, #\bits
    mvn     ip, #0
    lsr     ip, ip, #(32-\bits)
1:
    subs    r2, r2, #\group
    blo     2f
    ldr     r5, [r4],#4
    and     r6, r5, ip
.if \bits == 16
    lsr     r7, r5, #16
.else
    and     r7, ip, r5, lsr #\bits
    and     r8, ip, r5, lsr #(2*\bits)
.endif
.if \group == 4
    lsr     r9, r5, #24
.endif
    cmp     r6, r3
    cmplo   r7, r3
.if \group >= 3
    cmplo   r8, r3
.endif
.if \group == 4
    cmplo   r9, r3
.endif
    bhs     8f
    ldr     r6, [r1,r6,lsl #2]
    ldr     r7, [r1,r7,lsl #2]
.if \group >= 3
    ldr     r8, [r1,r8,lsl #2]
.endif
.if \group == 4
    ldr     r9, [r1,r9,lsl #2]
    stmia   r0!, {r6-r9}
.elseif \group == 3
    stmia   r0!, {r6-r8}
.else
    stmia   r0!, {r6,r7}
.endif
    b       1b
2:
    adds    r2, r2, #\group
    beq     9f
    b       7f
.endm
worldExpandGx:
    push    {r4-r9,lr}
    add     r4, r1, r3, lsl #2
    cmp     r3, #256
    bhi     3f
    unpack  4,8
3:
    cmp     r3, #1024
    bhi     4f
    unpack  3,10
4:
    unpack  2,16
7:
    ldr     r5, [r4]
6:
    and     r6, r5, ip
    cmp     r6, r3
    bhs     8f
    ldr     r6, [r1,r6,lsl #2]
    lsr     r5, r5, lr
    str     r6, [r0],#4
    subs    r2, r2, #1
    bne     6b
9:
    mov     r0, #1
    pop     {r4-r9,pc}
8:
    mov     r0, #0
    pop     {r4-r9,pc}
.size worldExpandGx, .-worldExpandGx
