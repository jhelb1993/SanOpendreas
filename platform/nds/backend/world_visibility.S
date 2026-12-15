.syntax unified
.cpu arm946e-s
.arm
.macro begin name
.section .itcm.text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm


// Scan [first,end) until a surviving instance. Return pointer and tagged d2.
// Filter = models, count, hidden, missingOnly, counters, packed moving gates.
begin worldNextCandidate
    push    {r4-r10,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    ldr     r8, [r7]
    ldr     r9, [r7,#8]
    ldr     ip, [r7,#12]
    ldr     r10,[r7,#20]
    orr     r9, r9, ip, lsl #16
1:
    cmp     r5, r6
    movhs   r0, #0
    pophs   {r4-r10,pc}
    ldrh    r0, [r5,#30]
    add     r2, r8, r0, lsl #3
    cmn     r10, #1
    beq     5f
    cmp     r0, r10, lsr #16
    beq     3f
    mov     ip, r10, lsl #16
    cmp     r0, ip, lsr #16
    beq     3f
5:
    ldrh    r1, [r2,#6]
    // Bit 16 requests missing slots only. Residents encode slot < 510.
    tst     r9, #0x10000
    beq     2f
    cmp     r1, #0xff00
    blo     3f
2:
    ands    ip, r1, r9
    bne     4f
    mov     r0, r4
    mov     r1, r5
    ldr     r3, [r7,#4]
    bl      worldInstanceTest
    cmn     r0, #1
    movne   r1, r0
    movne   r0, r5
    popne   {r4-r10,pc}
3:
    add     r5, r5, #40
    b       1b
4:
    ldr     r2, [r7,#16]
.irp k,0,1,2
    tst     ip, #(1<<\k)
    ldrhne  r0, [r2,#(2*\k)]
    addne   r0, r0, #1
    strhne  r0, [r2,#(2*\k)]
.endr
    b       3b
end worldNextCandidate

// near, view, apparent, bits (retained, ground, exit floor, HD, draw last).
// r0 = admission score | (sort band << 18). Thresholds are in sixteenths.
begin worldVisibilityRank
    sub     r1, r1, r0
    cmp     r1, #0
    movlt   r1, #0
    cmp     r1, #8000
    movgt   r1, #8000
    add     r1, r1, r1, lsl #1
    add     r2, r2, r1
    tst     r3, #1
    subne   r0, r0, #128
    addne   r2, r2, #1024
    mov     r1, #0
    cmp     r0, #1920
    movlt   r1, #1
    cmp     r0, #1280
    movlt   r1, #2
    cmp     r0, #512
    movlt   r1, #3
    tst     r3, #2
    movne   r1, #4
    tst     r3, #4
    addne   r2, r2, #4096
    add     r0, r2, r1, lsl #15
    tst     r3, #16
    movne   r1, #0
    addeq   r1, r1, #1
    lsl     r1, r1, #1
    tst     r3, #8
    addne   r0, r0, #256
    addne   r1, r1, #1
    orr     r0, r0, r1, lsl #18
    bx      lr
end worldVisibilityRank

// Vis base, count, instance, packed rank. Most frames only append.
begin worldAdmitVisible
    cmp     r1, #384
    bhs     1f
    add     ip, r0, r1, lsl #3
    add     r0, r1, #1
    stmia   ip, {r2,r3}
    bx      lr
1:
    push    {r4-r6,lr}
    mov     r4, r0
    mov     r5, r2
    mov     r6, r3
    bl      worldWeakestVisible
    add     ip, r4, r0, lsl #3
    ldr     r2, [ip,#4]
    lsl     r3, r6, #14
    cmp     r3, r2, lsl #14
    stmhi   ip, {r5,r6}
    mov     r0, #384
    pop     {r4-r6,pc}
end worldAdmitVisible
