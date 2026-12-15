.syntax unified
.arm
.section .text.timeBlendColours,"ax",%progbits
.balign 4
.global timeBlendColours
.type timeBlendColours,%function
// Two channels per multiply. With Q8 weights summing to 256 each
// 16-bit lane holds at most 65280. Input and output may alias.
timeBlendColours:
    push    {r4-r7}
    rsb     ip, r3, #256
    mov     r7, #24
1:
    ldrh    r4, [r1], #2
    ldrh    r5, [r2], #2
    orr     r4, r4, r4, lsl #8
    orr     r5, r5, r5, lsl #8
    bic     r4, r4, #0xff00
    bic     r5, r5, #0xff00
    mul     r6, r4, ip
    mla     r6, r5, r3, r6
    and     r4, r6, #0xff000000
    and     r5, r6, #0xff00
    orr     r4, r5, r4, lsr #8
    lsr     r4, r4, #8
    strh    r4, [r0], #2
    subs    r7, r7, #1
    bne     1b
    pop     {r4-r7}
    bx      lr
.size timeBlendColours, .-timeBlendColours
