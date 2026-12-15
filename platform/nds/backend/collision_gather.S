.syntax unified
.cpu arm946e-s
.arm
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm


// Sector cursor, remaining count, ModelIndex[], Q4 focus {x,y,z,range}.
// Return number skipped in r0 and squared distance of the first hit in r1.
// Keep the same strict reach test as collision::gather.
begin colNextInRange
    push    {r4-r11,lr}
    ldmia   r3, {r4-r7}
    mov     r8, #0
1:
    cmp     r8, r1
    bhs     3f
    ldrh    ip, [r0,#30]
    add     ip, ip, ip, lsl #1
    ldr     r3, [r2,ip,lsl #2]
    add     ip, r2, ip, lsl #2
    cmp     r3, #0
    beq     2f
    ldrh    r3, [ip,#8]
    add     r3, r3, r7
    cmp     r3, #0x6000
    bhi     2f
    ldmia   r0, {r9-r11}
.macro check_axis delta,eye
    rsb     \delta, \eye, \delta, asr #8
    add     ip, \delta, r3
    cmp     ip, r3, lsl #1
    bhi     2f
.endm
    check_axis r9,r4
    check_axis r10,r5
    check_axis r11,r6
    smulbb  ip, r9, r9
    smulbb  lr, r3, r3
    smlabb  ip, r10, r10, ip
    smlabb  ip, r11, r11, ip
    cmp     ip, lr
    movlo   r1, ip
    blo     3f
2:
    add     r0, r0, #40
    add     r8, r8, #1
    b       1b
3:
    mov     r0, r8
    pop     {r4-r11,pc}
end colNextInRange

// Near*, Instance*, Model*. Convert GL rows to SA and transform local
// box centre and half extents. Leave model pointer and metadata to C++.
begin colBuildNear
    push    {r4-r11,lr}
    ldmia   r1, {r3-r5}
    stmia   r0, {r3-r5}
.irp offset,12,18,24
    ldrsh   r3, [r1,#\offset]
    ldrsh   r4, [r1,#(\offset+4)]
    ldrsh   r5, [r1,#(\offset+2)]
    rsb     r4, r4, #0
    strh    r3, [r0,#\offset]
    strh    r4, [r0,#(\offset+2)]
    strh    r5, [r0,#(\offset+4)]
.endr
.macro box_axis offset,center,extent
    ldrsh   r1, [r2,#\offset]
    ldrsh   r3, [r2,#(\offset+6)]
    add     \center, r1, r3
    sub     \extent, r3, r1
    // Signed C++ division by two truncates toward zero.
    add     \center, \center, \center, lsr #31
    asr     \center, \center, #1
    add     \extent, \extent, \extent, lsr #31
    asr     \extent, \extent, #1
    add     \extent, \extent, #2
.endm
    box_axis 0,r4,r7
    box_axis 2,r5,r8
    box_axis 4,r6,r9
    mov     r1, #0
1:
    add     r2, r0, r1, lsr #1
    ldrsh   r3, [r2,#12]
    ldrsh   ip, [r2,#18]
    ldrsh   lr, [r2,#24]
    mul     r10, r4, r3
    mla     r10, r5, ip, r10
    mla     r10, r6, lr, r10
.irp reg,r3,ip,lr
    cmp     \reg, #0
    rsblt   \reg, \reg, #0
.endr
    mul     r11, r7, r3
    mla     r11, r8, ip, r11
    mla     r11, r9, lr, r11
    ldr     r3, [r0,r1]
    asr     r10, r10, #12
    add     r10, r10, r3, asr #5
    mov     r3, #1
    add     r11, r3, r11, asr #12
    add     r2, r0, r1
    sub     ip, r10, r11
    add     lr, r10, r11
    str     ip, [r2,#40]
    str     lr, [r2,#52]
    add     r1, r1, #4
    cmp     r1, #12
    blo     1b
    pop     {r4-r11,pc}
end colBuildNear

// Box*, centre, output unit direction. Preserve the first minimum on ties.
begin colBoxExit
    push    {r4-r8,lr}
    mvn     r3, #0x80000000
    mov     r4, #0
    mov     r5, #0
    mov     r6, #1
1:
    ldr     ip, [r1,r4]
    ldrsh   r7, [r0]
    ldrsh   r8, [r0,#6]
    sub     r7, ip, r7
    sub     r8, r8, ip
    cmp     r7, r3
    movlt   r3, r7
    movlt   r5, r4
    mvnlt   r6, #0
    cmp     r8, r3
    movlt   r3, r8
    movlt   r5, r4
    movlt   r6, #1
    mov     ip, #0
    str     ip, [r2,r4]
    add     r0, r0, #2
    add     r4, r4, #4
    cmp     r4, #12
    blo     1b
    str     r6, [r2,r5]
    mov     r0, r3
    pop     {r4-r8,pc}
end colBoxExit
