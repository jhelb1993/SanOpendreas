.syntax unified
.arm

// r3 retains the compressed byte for both samples.
.macro sample
    add     ip, r5, r8, lsl #1
    ldrh    r10, [ip]
    and     ip, r9, #7
    ldrsb   ip, [r6, ip]
    lsr     r11, r10, #3
    tst     r9, #4
    addne   r11, r11, r10
    tst     r9, #2
    addne   r11, r11, r10, lsr #1
    tst     r9, #1
    addne   r11, r11, r10, lsr #2
    tst     r9, #8
    addeq   r7, r7, r11
    subne   r7, r7, r11
    cmp     r7, lr
    movgt   r7, lr
    cmn     r7, lr
    rsblt   r7, lr, #0
    adds    r8, r8, ip
    movmi   r8, #0
    cmp     r8, #88
    movgt   r8, #88
    cmp     r0, #0
    strhne  r7, [r0], #2
.endm

.section .text.audioDecodeIma,"ax",%progbits
.balign 4
.global audioDecodeIma
.type audioDecodeIma,%function
audioDecodeIma:
    cmp     r2, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldr     r4, [sp, #36]
    ldr     r5, [sp, #40]
    ldr     r6, [sp, #44]
    ldmia   r4, {r7,r8}
    mov     lr, #0x8000
    sub     lr, lr, #1
    cmp     r3, #0
    ldrbne  r3, [r1], #1
    bne     2f
1:
    ldrb    r3, [r1], #1
    and     r9, r3, #15
    sample
    subs    r2, r2, #1
    beq     3f
2:
    mov     r9, r3, lsr #4
    sample
    subs    r2, r2, #1
    bne     1b
3:
    stmia   r4, {r7,r8}
    pop     {r4-r11,pc}
.size audioDecodeIma, .-audioDecodeIma
.ltorg

// CAESoundManager: gather eligible slots (max 32) in original order.
// Convert the finite dB value to signed sixteenths, truncating toward zero.
.section .text.audioCandidates,"ax",%progbits
.balign 4
.global audioCandidates
.type audioCandidates,%function
audioCandidates:
    push    {r4-r9,lr}
    mov     r4, #0
    mov     r5, #0
    ldr     r9, =0xc2700000    @ -60 dB
1:
    cmp     r4, r1
    bhs     4f
    ldrb    ip, [r0,#75]
    cmp     ip, #0
    beq     3f
    ldrb    ip, [r0,#36]
    cmp     ip, #0
    bne     3f
    ldrsb   r6, [r0,#74]
    ldr     r7, [r0,#52]
    cmp     r6, #0
    bge     2f
    cmp     r7, r9
    bhs     3f
    ldrb    ip, [r0,#76]
    cmp     ip, #0
    bne     2f
    ldrb    ip, [r0,#77]
    cmp     ip, #0
    bne     3f
2:
    mov     r8, r7, lsl #1
    mov     ip, r8, lsr #24
    mov     r8, r8, lsl #7
    orr     r8, r8, #0x80000000
    rsb     ip, ip, #154
    mov     r8, r8, lsr ip
    cmp     r7, #0
    rsbmi   r8, r8, #0
    ldrh    ip, [r0,#32]
    cmp     r6, #0
    blt     6f
    add     r8, r8, #48
    tst     ip, #2
    addeq   r8, r8, #16000
6:
    tst     ip, #16
    addne   r8, r8, #8000
    strb    r4, [r2,r5]
    str     r8, [r3,r5,lsl #2]
    add     r5, r5, #1
3:
    add     r4, r4, #1
    add     r0, r0, #84
    b       1b
4:
    mov     r0, r5
    pop     {r4-r9,pc}
.size audioCandidates, .-audioCandidates
.ltorg

// Partial selection with the same strict comparison and swaps as C++.
// Return a bit per winning sound for constant-time channel retention.
.section .text.audioSelect,"ax",%progbits
.balign 4
.global audioSelect
.type audioSelect,%function
audioSelect:
    push    {r4-r9,lr}
    mov     r4, #0
    mov     r5, #0
    mov     lr, #1
1:
    cmp     r4, r3
    bhs     4f
    mov     r6, r4
    ldr     r7, [r1,r4,lsl #2]
    add     r8, r4, #1
2:
    cmp     r8, r2
    bhs     3f
    ldr     ip, [r1,r8,lsl #2]
    cmp     ip, r7
    movgt   r6, r8
    movgt   r7, ip
    add     r8, r8, #1
    b       2b
3:
    ldrb    r8, [r0,r6]
    ldrb    r9, [r0,r4]
    ldr     ip, [r1,r4,lsl #2]
    strb    r8, [r0,r4]
    strb    r9, [r0,r6]
    str     r7, [r1,r4,lsl #2]
    str     ip, [r1,r6,lsl #2]
    orr     r5, r5, lr, lsl r8
    add     r4, r4, #1
    b       1b
4:
    mov     r0, r5
    pop     {r4-r9,pc}
.size audioSelect, .-audioSelect
