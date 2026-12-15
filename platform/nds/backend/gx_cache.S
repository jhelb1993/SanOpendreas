// Direct-mapped per-atomic cache of GX coordinates. Only position is
// reusable: UV repeat origins, normals and lighting stay with each corner.
.syntax unified
.arm
.section .itcm.text.gxCachedLitVertex,"ax",%progbits
.balign 4
.global gxCachedLitVertex
.type gxCachedLitVertex,%function
// r0 cache, r1 vertex index, r2 slot mask, r3 builder.
// Stack arguments match gxLitVertex, including its nullable colour pointer.
gxCachedLitVertex:
    and     r2, r1, r2
    add     ip, r0, r2, lsl #3
    ldrh    r2, [ip,#30]
    cmp     r2, r1
    bne     .Lmiss
    ldr     r0, [r0]
    ldr     r1, [ip,#24]
    ldrh    r2, [ip,#28]
    b       gxLitVertex
.Lmiss:
    push    {r3-r7,lr}
    sub     sp, sp, #16             // fifth argument, then XYZ
    mov     r4, r0
    mov     r5, ip
    mov     r6, r1
    add     r7, r1, r1, lsl #1
    add     r0, r4, #4
    ldmia   r0, {r0-r2}            // positions, header, optional frame
    add     r0, r0, r7, lsl #1
    add     r3, sp, #4
    ldr     r7, [r4,#16]
    cmp     r2, #0
    beq     .Lvehicle
    ldr     ip, [r4,#20]
    str     ip, [sp]
    bl      worldPosition
    b       .Lpack
.Lvehicle:
    mov     r2, r7
    bl      vehiclePosition         // already shifted by scaleExp
    mov     r7, #0
.Lpack:
    add     r0, sp, #4
    ldmia   r0, {r1-r3}
    asr     r1, r1, r7
    asr     r2, r2, r7
    asr     r3, r3, r7
    lsl     r1, r1, #16
    lsr     r1, r1, #16
    orr     r1, r1, r2, lsl #16
    lsl     r2, r3, #16
    lsr     r2, r2, #16
    str     r1, [r5,#24]
    strh    r2, [r5,#28]
    strh    r6, [r5,#30]
    ldr     r0, [r4]
    add     sp, sp, #16
    pop     {r3-r7,lr}
    b       gxLitVertex
.size gxCachedLitVertex, .-gxCachedLitVertex

// Vehicle triangles never need a fourth UV for a strip. Gather all three
// aligned pairs, shift by whole repeats and pack without a temporary array.
// r0 UVs, r1 indices, r2 Q16 scales and negative periods, r3 packed output.
.section .text.vehicleTriangleUV,"ax",%progbits
.balign 4
.global vehicleTriangleUV
.type vehicleTriangleUV,%function
vehicleTriangleUV:
    push    {r4-r10,lr}
    ldmia   r1, {r4-r6}
    ldmia   r2, {r7-r10}
    ldr     r4, [r0,r4,lsl #2]
    ldr     r5, [r0,r5,lsl #2]
    ldr     r6, [r0,r6,lsl #2]
    smulwb  r0, r7, r4
    smulwt  r1, r8, r4
    smulwb  r2, r7, r5
    smulwt  r4, r8, r5
    smulwb  r5, r7, r6
    smulwt  r6, r8, r6
    cmp     r0, r2
    movlt   r7, r0
    movge   r7, r2
    cmp     r1, r4
    movlt   r8, r1
    movge   r8, r4
    cmp     r5, r7
    movlt   r7, r5
    cmp     r6, r8
    movlt   r8, r6
    and     r7, r7, r9
    and     r8, r8, r10
    mov     ip, #32768
    sub     ip, ip, #1
.irp reg,r0,r2,r5
    sub     \reg, \reg, r7
    cmp     \reg, ip
    movgt   \reg, ip
.endr
.irp reg,r1,r4,r6
    sub     \reg, \reg, r8
    cmp     \reg, ip
    movgt   \reg, ip
.endr
    orr     r0, r0, r1, lsl #16
    orr     r2, r2, r4, lsl #16
    orr     r5, r5, r6, lsl #16
    stmia   r3, {r0,r2,r5}
    pop     {r4-r10,pc}
.size vehicleTriangleUV, .-vehicleTriangleUV

// Both cache sizes are multiples of eight. Invalidate tags only, leaving
// the packed data untouched until the first miss in this geometry.
.section .text.gxResetVertexTags,"ax",%progbits
.balign 4
.global gxResetVertexTags
.type gxResetVertexTags,%function
gxResetVertexTags:
    mvn     r2, #0
1:
.irp offset,6,14,22,30,38,46,54,62
    strh    r2, [r0,#\offset]
.endr
    add     r0, r0, #64
    subs    r1, r1, #8
    bhi     1b
    bx      lr
.size gxResetVertexTags, .-gxResetVertexTags
