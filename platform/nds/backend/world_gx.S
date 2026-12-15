// DGXL v2. r0 output, r1 dictionary followed by indices, r2 word count,
// r3 dictionary size. Reject invalid indices before the corresponding load.
.syntax unified
.cpu arm946e-s
.arm
.section .text.worldExpandGx,"ax",%progbits
.balign 4
.global worldExpandGx
.type worldExpandGx,%function
.macro unpack group, bits
1:
    ldr     r5, [r4], #4
.rept \group
    lsl     ip, r5, #(32-\bits)
    lsr     ip, ip, #(32-\bits)
    cmp     ip, r3
    bhs     8f
    ldr     ip, [r1,ip,lsl #2]
    lsr     r5, r5, #\bits
    str     ip, [r0], #4
    subs    r2, r2, #1
    beq     9f
.endr
    b       1b
.endm
worldExpandGx:
    push    {r4,r5}
    cmp     r2, #0
    beq     9f
    add     r4, r1, r3, lsl #2
    cmp     r3, #256
    bhi     2f
    unpack  4, 8
2:
    cmp     r3, #1024
    bhi     3f
    unpack  3, 10
3:
    unpack  2, 16
8:
    mov     r0, #0
    pop     {r4,r5}
    bx      lr
9:
    mov     r0, #1
    pop     {r4,r5}
    bx      lr
.size worldExpandGx, .-worldExpandGx
