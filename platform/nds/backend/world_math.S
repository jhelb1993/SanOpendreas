.syntax unified
.arm
// Signed row-vector transform. Round once after a full Q12 dot product.
// Rotation rows in DMDL frames are int16. Compiled matrices are int32.
.macro dot column, half, bounds=0
.if \half
    ldrsh   r7, [r1,#(2*\column)]
    ldrsh   r8, [r1,#(2*\column+6)]
.else
    ldr     r7, [r2,#(4*\column)]
    ldr     r8, [r2,#(4*\column+12)]
.endif
    smull   r9, r10, r4, r7
.if \half
    ldrsh   r7, [r1,#(2*\column+12)]
.else
    ldr     r7, [r2,#(4*\column+24)]
.endif
    smlal   r9, r10, r5, r8
    smlal   r9, r10, r6, r7
    lsr     r9, r9, #12
    orr     r9, r9, r10, lsl #20
.if \half
    ldreq   r8, [r2,#(4*\column)]
    addeq   r9, r9, r8
    str     r9, [r0], #4
.else
    ldr     r8, [r2,#(36+4*\column)]
    add     r9, r9, r8
.if \bounds
    ldr     r7, [r11,#(4*\column)]
    ldr     r8, [lr,#(4*\column)]
    cmp     r9, r7
    strlt   r9, [r11,#(4*\column)]
    cmp     r9, r8
    strgt   r9, [lr,#(4*\column)]
.else
    str     r9, [r3,#(4*\column)]
.endif
.endif
.endm

.section .text.worldCompose,"ax",%progbits
.global worldCompose
.type worldCompose,%function
worldCompose:
    push    {r4-r10,lr}
    mov     r3, #4
1:  ldmia   r0, {r4-r6}
    subs    r3, r3, #1
    dot     0, 1
    dot     1, 1
    dot     2, 1
    bne     1b
    pop     {r4-r10,pc}
.size worldCompose,.-worldCompose

.section .itcm.text.worldPosition,"ax",%progbits
.global worldPosition
.type worldPosition,%function
worldPosition:
    push    {r4-r10,lr}
    ldrsb   r12, [r1,#9]
    ldrsh   r4, [r0]
    ldrsh   r5, [r0,#2]
    ldrsh   r6, [r0,#4]
    add     r1, r1, #12
    ldmia   r1, {r7-r9}
    rsbs    r0, r12, #0
    addle   r4, r7, r4, lsl r12
    addle   r5, r8, r5, lsl r12
    addle   r6, r9, r6, lsl r12
    addgt   r4, r7, r4, asr r0
    addgt   r5, r8, r5, asr r0
    addgt   r6, r9, r6, asr r0
    ldr     r0, [sp,#32]
    cmp     r0, #0
    beq     1f
    add     r0, r2, #36
    ldmia   r0, {r7-r9}
    add     r4, r4, r7
    add     r5, r5, r8
    add     r6, r6, r9
    stmia   r3, {r4-r6}
    pop     {r4-r10,pc}
1:  dot     0, 0
    dot     1, 0
    dot     2, 0
    pop     {r4-r10,pc}
.size worldPosition,.-worldPosition

// Project the bounded sector/instance deltas against all three camera
// axes. Reject behind-camera and horizontal misses before the next axis.
.macro project offset, dst, wide
.if \wide
    // Transformed model centres may lie outside signed halfword range.
    ldrsh   r4, [r0,#\offset]
    ldrsh   r5, [r0,#(\offset+2)]
    mul     \dst, r1, r4
    ldrsh   r4, [r0,#(\offset+4)]
    mla     \dst, r2, r5, \dst
    mla     \dst, r3, r4, \dst
.else
    ldr     r4, [r0,#\offset]
    ldrsh   r5, [r0,#(\offset+4)]
    smulbb  \dst, r1, r4
    smlabt  \dst, r2, r4, \dst
    smlabb  \dst, r3, r5, \dst
.endif
    asr     \dst, \dst, #12
.endm
.macro plane offset, tangent, wide
    project \offset, r8, \wide
    ldrsh   r4, [r0,#\tangent]
    ldrsh   r5, [r0,#(\tangent+4)]
    mul     r9, r6, r4
    mul     r12, r7, r5
    cmp     r8, #0
    rsblt   r8, r8, #0
    asr     r9, r9, #12
    add     r9, r9, r12, asr #12
    cmp     r8, r9
.endm
.macro frustum name, section, wide
.section .\section\().\name,"ax",%progbits
.global \name
.type \name,%function
\name:
    push    {r4-r9}
    ldr     r7, [sp,#24]
    project 12, r6, \wide
    cmn     r6, r7
    ble     1f
    plane   20, 44, \wide
    bgt     1f
    plane   28, 46, \wide
    movle   r0, #1
    movgt   r0, #0
    pop     {r4-r9}
    bx      lr
1:  mov     r0, #0
    pop     {r4-r9}
    bx      lr
.size \name,.-\name
.endm
frustum worldInFrustum, itcm.text, 0
frustum worldWideFrustum, text, 1

// Cam, Instance, ModelLite, number of models. Return UINT_MAX on rejection,
// otherwise d^2 with bit 31 set if outside the frustum. The view cache needs
// outside candidates too, for turn-around and streaming hysteresis.
.section .itcm.text.worldInstanceTest,"ax",%progbits
.balign 4
.global worldInstanceTest
.type worldInstanceTest,%function
worldInstanceTest:
    push    {r4-r10,lr}
    ldrb    r4, [r2,#4]
    ldrb    r5, [r2,#5]
    cmp     r4, r5
    beq     2f
    ldr     r6, [r0,#52]
    bgt     1f
    cmp     r6, r4
    blt     9f
    cmp     r6, r5
    bge     9f
    b       2f
1:
    cmp     r6, r4
    bge     2f
    cmp     r6, r5
    bge     9f
2:
    ldrh    r7, [r2,#2]
    ldr     r8, [r0,#40]
    lsl     r7, r7, #4
    add     r8, r8, r7
    cmp     r8, #0x6000
    bhi     9f
    ldmia   r1, {r4-r6}
.macro delta reg, offset
    ldr     ip, [r0,#\offset]
    rsb     \reg, ip, \reg, asr #8
    add     ip, \reg, r8
    cmp     ip, r8, lsl #1
    bhi     9f
.endm
    delta r4,0
    delta r5,4
    delta r6,8
    smulbb  r9, r4, r4
    smlabb  r9, r5, r5, r9
    smlabb  r9, r6, r6, r9
    mov     lr, r8
    ldrh    r8, [r2]
    ldrh    r10, [r1,#32]
    ldrh    ip, [r1,#34]
    // Only linked HD can extend its draw distance to the switch.
    cmp     ip, r3
    bhs     3f
    tst     r10, #0x8000
    bne     3f
    cmp     r8, r10
    movlo   r8, r10
3:
    add     r8, r7, r8, lsl #4
    // Apply the smaller of view reach and model reach. The former
    // was already limited to 0x6000, so only one square is needed.
    cmp     r8, lr
    movhi   r8, lr
    mul     ip, r8, r8
    cmp     r9, ip
    bhi     9f
    ldrb    ip, [r0,#36]
    cmp     ip, #0
    moveq   r0, r9
    popeq   {r4-r10,pc}
    mov     r1, r4
    mov     r2, r5
    mov     r3, r6
    // Use the same planes as worldInFrustum without a second call
    // and stack frame. r10 preserves d^2 across both plane tests.
    mov     r10, r9
    project 12, r6, 0
    cmn     r6, r7
    ble     8f
    plane   20, 44, 0
    bgt     8f
    plane   28, 46, 0
    movle   r0, r10
    pople   {r4-r10,pc}
8:
    orr     r0, r10, #0x80000000
    pop     {r4-r10,pc}
9:
    mvn     r0, #0
    pop     {r4-r10,pc}
.size worldInstanceTest, .-worldInstanceTest

// Gather the three aligned UV pairs together. The high word multiply
// performs the conversion to GX 12.4, including negative repeats.
.section .text.worldTriangleUV,"ax",%progbits
.global worldTriangleUV
.type worldTriangleUV,%function
worldTriangleUV:
    push    {r4-r10,lr}
    ldmia   r1, {r4-r6}
    ldr     r7, [sp,#32]
    ldr     r8, [sp,#36]
    ldr     r4, [r0,r4,lsl #2]
    ldr     r5, [r0,r5,lsl #2]
    ldr     r6, [r0,r6,lsl #2]
    mvn     r9, #0x80000000
    mov     r10, r9
.irp pair,r4,r5,r6
    smulwb  r1, r2, \pair
    smulwt  r12, r3, \pair
    cmp     r1, r9
    movlt   r9, r1
    cmp     r12, r10
    movlt   r10, r12
    str     r1, [r7], #4
    str     r12, [r8], #4
.endr
    mov     r0, r9
    mov     r1, r10
    pop     {r4-r10,pc}
.size worldTriangleUV,.-worldTriangleUV

// Rotated bounds pass. r0 XYZ halfwords, r1 header, r2 matrix, r3 count.
// Merge each transformed point directly into the two caller-owned bounds.
.section .text.worldRotatedBounds,"ax",%progbits
.balign 4
.global worldRotatedBounds
.type worldRotatedBounds,%function
worldRotatedBounds:
    cmp     r3, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldr     r11, [sp, #36]
    ldr     lr, [sp, #40]
1:
    ldrsb   ip, [r1, #9]
    ldrsh   r4, [r0], #2
    ldrsh   r5, [r0], #2
    ldrsh   r6, [r0], #2
    add     r7, r1, #12
    ldmia   r7, {r7-r9}
    rsbs    r10, ip, #0
    addle   r4, r7, r4, lsl ip
    addle   r5, r8, r5, lsl ip
    addle   r6, r9, r6, lsl ip
    addgt   r4, r7, r4, asr r10
    addgt   r5, r8, r5, asr r10
    addgt   r6, r9, r6, asr r10
    dot     0, 0, 1
    dot     1, 0, 1
    dot     2, 0, 1
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r11,pc}
.size worldRotatedBounds, .-worldRotatedBounds

// First triangle indices, following three raw indices (halfword aligned),
// vertex count. Return a cyclic rotation for (a,b,c),(c,b,d), or -1.
// The three rotations can only match distinct edges of nondegenerate faces.
.section .text.worldStripPair,"ax",%progbits
.balign 4
.global worldStripPair
.type worldStripPair,%function
worldStripPair:
    push    {r4-r9,lr}
    ldmia   r0, {r3-r5}
    cmp     r3, r4
    cmpne   r4, r5
    cmpne   r5, r3
    beq     4f
    ldrh    r6, [r1]
    ldrh    r7, [r1,#2]
    ldrh    r8, [r1,#4]
    mov     r9, #0
1:
    cmp     r6, r5
    cmpeq   r7, r4
    moveq   ip, r8
    beq     3f
    cmp     r7, r5
    cmpeq   r8, r4
    moveq   ip, r6
    beq     3f
    cmp     r8, r5
    cmpeq   r6, r4
    moveq   ip, r7
    beq     3f
    mov     ip, r3
    mov     r3, r4
    mov     r4, r5
    mov     r5, ip
    add     r9, r9, #1
    cmp     r9, #3
    blo     1b
    b       4f
3:
    cmp     ip, r2
    bhs     4f
    cmp     ip, r3
    cmpne   ip, r4
    cmpne   ip, r5
    strne   ip, [r0,#12]
    movne   r0, r9
    popne   {r4-r9,pc}
4:
    mvn     r0, #0
    pop     {r4-r9,pc}
.size worldStripPair, .-worldStripPair

// Match a directed strip edge against a cyclic permutation of a face.
// The caller alternates a,b for the GX strip winding. No unaligned words.
.section .text.worldStripNext,"ax",%progbits
.balign 4
.global worldStripNext
.type worldStripNext,%function
worldStripNext:
    ldrh    ip, [r0]
    cmp     ip, r1
    beq     1f
    cmp     ip, r2
    beq     2f
    ldrh    ip, [r0,#2]
    cmp     ip, r1
    ldrheq  ip, [r0,#4]
    cmpeq   ip, r2
    ldrheq  ip, [r0]
    beq     3f
    b       4f
1:
    ldrh    ip, [r0,#2]
    cmp     ip, r2
    ldrheq  ip, [r0,#4]
    beq     3f
    b       4f
2:
    ldrh    ip, [r0,#4]
    cmp     ip, r1
    ldrheq  ip, [r0,#2]
    bne     4f
3:
    cmp     ip, r3
    bhs     4f
    cmp     ip, r1
    cmpne   ip, r2
    movne   r0, ip
    bxne    lr
4:
    mvn     r0, #0
    bx      lr
.size worldStripNext, .-worldStripNext

// In-place GX UV packing. r0 U (replaced with packed pairs), r1 V,
// r2/r3 repeat origins, stack count. Origins are floored to whole repeats.
.section .text.worldPackUV,"ax",%progbits
.balign 4
.global worldPackUV
.type worldPackUV,%function
worldPackUV:
    push    {r4-r6,lr}
    ldr     ip, [sp,#16]
    mov     r6, #32768
    sub     r6, r6, #1
1:
    subs    ip, ip, #1
    popmi   {r4-r6,pc}
    ldr     r4, [r0]
    ldr     r5, [r1], #4
    sub     r4, r4, r2
    sub     r5, r5, r3
    cmp     r4, r6
    movgt   r4, r6
    cmp     r5, r6
    movgt   r5, r6
    orr     r4, r4, r5, lsl #16
    str     r4, [r0], #4
    b       1b
.size worldPackUV, .-worldPackUV

// Scan a contiguous or strided sector range. r0 = camera, r1 = first
// sector, r2 = end (exclusive), r3 = byte stride. Return sector or null.
// Deltas bounded by 16384 give d² <= 3*2^28, so any radius >= 32768
// covers the whole range. Keep wide radii out of halfword multiplies.
.section .text.worldNextVisibleSector,"ax",%progbits
.balign 4
.global worldNextVisibleSector
.type worldNextVisibleSector,%function
worldNextVisibleSector:
    push    {r4-r11,lr}
    mov     r11, r1
    mov     lr, r2
    mov     r10, r3
    b       2f
1:
    add     r11, r11, r10
2:
    cmp     r11, lr
    movhs   r0, #0
    pophs   {r4-r11,pc}
    ldr     ip, [r11,#4]
    tst     ip, #0xff0000
    beq     1b
    movs    ip, ip, lsl #16
    beq     1b
    add     ip, r11, #12
    ldmia   ip, {r1-r3,r7}
    ldmia   r0, {r4-r6}
    sub     r1, r1, r4
    sub     r2, r2, r5
    sub     r3, r3, r6
.irp delta,r1,r2,r3
    add     ip, \delta, #0x4000
    cmp     ip, #0x8000
    bhi     1b
.endr
    smulbb  r8, r1, r1
    smlabb  r8, r2, r2, r8
    smlabb  r8, r3, r3, r8
    ldr     r4, [r0,#40]
    add     r4, r4, r7
    cmp     r4, #0x8000
    smulbblo r5, r4, r4
    cmplo   r5, r8
    blo     1b
    ldrb    ip, [r0,#36]
    cmp     ip, #0
    beq     3f
    add     r4, r7, #640
    cmp     r4, #0x8000
    bhs     3f
    smulbb  r5, r4, r4
    cmp     r8, r5
    bls     3f
    project 12, r6, 0
    cmn     r6, r7
    ble     1b
    plane   20, 44, 0
    bgt     1b
    plane   28, 46, 0
    bgt     1b
3:
    mov     r0, r11
    pop     {r4-r11,pc}
.size worldNextVisibleSector,.-worldNextVisibleSector
