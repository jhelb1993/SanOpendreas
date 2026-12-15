// ARM946E-S. Signed collision coordinates in 1/128 m, rotations in Q12.
.syntax unified
.arm
.macro begin name, section=text
.section .\section\().\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm

// Near starts with three Q12 positions followed by nine signed halfwords.
// Both endpoints of a ray share the translation and rotation loads.
.macro local name, pair
begin \name
    push    {r4-r11,lr}
    ldmia   r0!, {r4-r6}
    ldmia   r1, {r7-r9}
    sub     r7, r7, r4, asr #5
    sub     r8, r8, r5, asr #5
    sub     r9, r9, r6, asr #5
.if \pair
    ldmia   r3, {r10,r11,ip}
    sub     r4, r10, r4, asr #5
    sub     r5, r11, r5, asr #5
    sub     r6, ip, r6, asr #5
    ldr     r3, [sp, #36]
.endif
    mov     lr, #3
1:
    ldrsh   r10, [r0], #2
    ldrsh   r11, [r0], #2
    mul     r1, r7, r10
.if \pair
    mul     ip, r4, r10
.endif
    ldrsh   r10, [r0], #2
    mla     r1, r8, r11, r1
.if \pair
    mla     ip, r5, r11, ip
.endif
    mla     r1, r9, r10, r1
.if \pair
    mla     ip, r6, r10, ip
    asr     ip, ip, #12
    str     ip, [r3], #4
.endif
    asr     r1, r1, #12
    str     r1, [r2], #4
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r11,pc}
end \name
.endm
local colLocal, 0
local colLocalPair, 1

begin colWorldDir
    push    {r4-r7,lr}
    ldmia   r1, {r4-r6}
    mov     r7, #3
1:
    ldrsh   r3, [r0, #12]
    ldrsh   ip, [r0, #18]
    mul     r1, r4, r3
    ldrsh   r3, [r0, #24]
    mla     r1, r5, ip, r1
    add     r0, r0, #2
    mla     r1, r6, r3, r1
    asr     r1, r1, #12
    str     r1, [r2], #4
    subs    r7, r7, #1
    bne     1b
    pop     {r4-r7,pc}
end colWorldDir

// Overlap is inclusive. Stop on the first separating axis.
.macro overlap name, load, stride
begin \name, itcm.text
    push    {r4,lr}
.irp axis,0,1,2
    \load   ip, [r1, #(\axis * \stride)]
    ldr     r4, [r2, #(\axis * 4)]
    cmp     r4, ip
    \load   ip, [r0, #(\axis * \stride)]
    ldr     r4, [r3, #(\axis * 4)]
    bgt     1f
    cmp     r4, ip
    blt     1f
.endr
    mov     r0, #1
    pop     {r4,pc}
1:
    mov     r0, #0
    pop     {r4,pc}
end \name
.endm
overlap colOverlap16, ldrsh, 2
overlap colOverlap32, ldr, 4

// Reject a sphere against world bounds without building temporary corners.
// Return the first overlapping index or count. Re-enter after each match
// since push-out can change the centre. Near layout checked in collision_internal.h.
.macro sphereScan name, indirect
begin \name
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r10,lr}
    ldmia   r2, {r4-r6}
    add     r7, r4, r3
    add     r8, r5, r3
    add     r9, r6, r3
    sub     r4, r4, r3
    sub     r5, r5, r3
    sub     r6, r6, r3
    mov     r2, #0
1:
.if \indirect
    ldr     r3, [r0], #4
.else
    mov     r3, r0
    add     r0, r0, #64
.endif
    // Try Z first to discard roads below the vehicle body.
.irp axis,2,0,1
    ldr     ip, [r3, #(52+4*\axis)]
    ldr     r10, [r3, #(40+4*\axis)]
.if \axis == 2
    cmp     r6, ip
    cmple   r10, r9
.elseif \axis == 0
    cmp     r4, ip
    cmple   r10, r7
.else
    cmp     r5, ip
    cmple   r10, r8
.endif
    bgt     2f
.endr
    mov     r0, r2
    pop     {r4-r10,pc}
2:
    add     r2, r2, #1
    cmp     r2, r1
    blo     1b
    mov     r0, r2
    pop     {r4-r10,pc}
end \name
.endm
sphereScan colSphereNear, 0
sphereScan colSphereFocus, 1

// Triangle pointer array, low, high. Conditional comparisons avoid
// calculating and storing the triangle's bounding box.
begin colFaceBounds, itcm.text
    push    {r4-r8,lr}
    ldmia   r0, {r3-r5}
.irp axis,0,1,2
    ldrsh   r6, [r3, #(\axis*2)]
    ldrsh   r7, [r4, #(\axis*2)]
    ldrsh   r8, [r5, #(\axis*2)]
    ldr     ip, [r1, #(\axis*4)]
    ldr     r0, [r2, #(\axis*4)]
    cmp     r6, ip
    cmplt   r7, ip
    cmplt   r8, ip
    blt     1f
    cmp     r6, r0
    cmpgt   r7, r0
    cmpgt   r8, r0
    bgt     1f
.endr
    mov     r0, #1
    pop     {r4-r8,pc}
1:
    mov     r0, #0
    pop     {r4-r8,pc}
end colFaceBounds

// lo, hi, centre, closest point. Return whether centre was already inside.
begin colClampBox
    push    {r4-r6,lr}
    mov     ip, #1
.irp axis,0,1,2
    ldrsh   r4, [r0, #(\axis*2)]
    ldrsh   r5, [r1, #(\axis*2)]
    ldr     r6, [r2, #(\axis*4)]
    cmp     r6, r4
    movlt   r6, r4
    movlt   ip, #0
    cmp     r6, r5
    movgt   r6, r5
    movgt   ip, #0
    str     r6, [r3, #(\axis*4)]
.endr
    mov     r0, ip
    pop     {r4-r6,pc}
end colClampBox

// Signed plane numerator (point - vertex) dot normal, returned in r1:r0.
begin colPlane, itcm.text
    push    {r4-r7,lr}
    ldmia   r0, {r3-r5}
    ldrsh   r6, [r1]
    ldrsh   r7, [r1, #2]
    ldrsh   ip, [r1, #4]
    sub     r3, r3, r6
    sub     r4, r4, r7
    sub     r5, r5, ip
    ldrsh   r6, [r2]
    ldrsh   r7, [r2, #2]
    ldrsh   ip, [r2, #4]
    smull   r0, r1, r3, r6
    smlal   r0, r1, r4, r7
    smlal   r0, r1, r5, ip
    pop     {r4-r7,pc}
end colPlane

// Segment interpolation. Preserve the arithmetic Q16 shift for negative deltas.
.macro lerp name, load, stride
begin \name
    push    {r4-r6,lr}
.irp axis,0,1,2
    \load   r4, [r0, #(\axis * \stride)]
    \load   r5, [r1, #(\axis * \stride)]
    sub     r5, r5, r4
    smull   ip, r6, r5, r2
    lsr     ip, ip, #16
    orr     ip, ip, r6, lsl #16
    add     r4, r4, ip
    str     r4, [r3, #(\axis * 4)]
.endr
    pop     {r4-r6,pc}
end \name
.endm
lerp colLerp16, ldrsh, 2
lerp colLerp32, ldr, 4

// Compute both segment projection terms. (C-P).E and E.E can exceed 32 bits.
begin colProject
    push    {r4-r10,lr}
    mov     r4, #0
    mov     r5, #0
    mov     r6, #0
    mov     r7, #0
.irp axis,0,1,2
    ldrsh   r8, [r0, #(\axis*2)]
    ldrsh   r9, [r1, #(\axis*2)]
    ldr     r10, [r2, #(\axis*4)]
    sub     r9, r9, r8
    sub     r10, r10, r8
    smlal   r4, r5, r10, r9
    smlal   r6, r7, r9, r9
.endr
    stmia   r3, {r4-r7}
    pop     {r4-r10,pc}
end colProject

// Signed CCW edge test. Use (normal x edge).(hit - p) so only the
// final dot product needs 64 bits. |normal| <= 4096, |edge| <= 65535
// per component. Add max(|edge|)*4096 before testing the sign.
begin colInside, itcm.text
    push    {r4-r11,lr}
    mov     r3, #0
1:
    ldr     r4, [r0, r3]
    add     r3, r3, #4
    cmp     r3, #12
    ldrne   r5, [r0, r3]
    ldreq   r5, [r0]
    ldmia   r2, {r6-r8}
.macro delta h,e,off
    ldrsh   ip, [r4, #\off]
    ldrsh   \e, [r5, #\off]
    sub     \h, \h, ip
    sub     \e, \e, ip
.endm
    delta   r6,r9,0
    delta   r7,r10,2
    delta   r8,r11,4
    mov     lr, #0
.irp edge,r9,r10,r11
    cmp     \edge, #0
    rsblt   ip, \edge, #0
    movge   ip, \edge
    cmp     ip, lr
    movgt   lr, ip
.endr
    mov     r4, lr, lsl #12
    mov     r5, #0
.macro term h,ey,ez,ny,nz
    ldrsh   ip, [r1, #\nz]
    mul     lr, \ey, ip
    ldrsh   ip, [r1, #\ny]
    rsb     lr, lr, #0
    mla     lr, \ez, ip, lr
    smlal   r4, r5, \h, lr
.endm
    term    r6,r10,r11,2,4
    term    r7,r11,r9,4,0
    term    r8,r9,r10,0,2
    cmp     r5, #0
    movlt   r0, #0
    poplt   {r4-r11,pc}
    cmp     r3, #12
    bne     1b
    mov     r0, #1
    pop     {r4-r11,pc}
end colInside

// Find extrema in packed XYZ data before applying monotone scale and offset.
begin modelBounds16
    cmp     r1, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldrsh   r4, [r0], #2
    ldrsh   r5, [r0], #2
    ldrsh   r6, [r0], #2
    mov     r7, r4
    mov     r8, r5
    mov     r9, r6
    subs    r1, r1, #1
    beq     2f
1:
    ldrsh   r10, [r0], #2
    ldrsh   r11, [r0], #2
    ldrsh   ip, [r0], #2
.macro extend v,lo,hi
    cmp     \v, \lo
    movlt   \lo, \v
    cmp     \v, \hi
    movgt   \hi, \v
.endm
    extend  r10,r4,r7
    extend  r11,r5,r8
    extend  ip,r6,r9
    subs    r1, r1, #1
    bne     1b
2:
    stmia   r2, {r4-r6}
    stmia   r3, {r7-r9}
    pop     {r4-r11,pc}
end modelBounds16

// CCollision::ProcessSphereTriangle. Return the full squared distance
// and optionally keep the delta for the push-out direction.
begin colDeltaSquared
    push    {r4-r8,lr}
    ldmia   r0, {r3-r5}
    ldmia   r1, {r6-r8}
    sub     r3, r3, r6
    sub     r4, r4, r7
    sub     r5, r5, r8
    smull   r0, r1, r3, r3
    cmp     r2, #0
    stmne   r2, {r3-r5}
    smlal   r0, r1, r4, r4
    smlal   r0, r1, r5, r5
    pop     {r4-r8,pc}
end colDeltaSquared

// Centre, signed Q12 normal, signed distance, nearest point.
begin colPlanePoint
    push    {r4-r6,lr}
    mov     ip, #3
1:
    ldrsh   r4, [r1], #2
    ldr     r5, [r0], #4
    mul     r6, r2, r4
    sub     r5, r5, r6, asr #12
    str     r5, [r3], #4
    subs    ip, ip, #1
    bne     1b
    pop     {r4-r6,pc}
end colPlanePoint

// Scan up to 32 contiguous Near entries. Inclusive bounds, bit zero
// corresponds to the first slot so callers retain first-hit ordering.
begin colNearMask
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldmia   r2, {r4-r6}
    ldmia   r3, {r7-r9}
    mov     r10, #1
    mov     r11, #0
1:
.macro nearAxis off, low, high
    ldr     ip, [r0,#(52+\off)]
    ldr     lr, [r0,#(40+\off)]
    cmp     ip, \low
    cmpge   \high, lr
    blt     2f
.endm
    nearAxis 0, r4, r7
    nearAxis 4, r5, r8
    nearAxis 8, r6, r9
    orr     r11, r11, r10
2:
    add     r0, r0, #64
    mov     r10, r10, lsl #1
    subs    r1, r1, #1
    bne     1b
    mov     r0, r11
    pop     {r4-r11,pc}
end colNearMask

// Walk the face BVH until the next overlapping leaf. Stack state is
// {unsigned count, uint16_t pending[48]}. Return the packed a/b word,
// including the leaf bit, or zero when all branches are exhausted.
begin colNextLeaf
    push    {r4-r11,lr}
    ldmia   r1, {r4-r6}
    ldmia   r2, {r7-r9}
    ldr     r10, [r3]
    add     r11, r3, #4
1:
    cmp     r10, #0
    moveq   r0, #0
    beq     3f
    sub     r10, r10, #1
    add     r1, r11, r10, lsl #1
    ldrh    r2, [r1]
    add     r2, r0, r2, lsl #4
.macro nodeAxis off, low, high
    ldrsh   ip, [r2,#(6+\off)]
    ldrsh   lr, [r2,#\off]
    cmp     ip, \low
    cmpge   \high, lr
    blt     1b
.endm
    nodeAxis 0, r4, r7
    nodeAxis 2, r5, r8
    nodeAxis 4, r6, r9
    ldr     ip, [r2,#12]
    tst     ip, #0x80000000
    movne   r0, ip
    bne     3f
    cmp     r10, #46
    bhi     1b
    mov     lr, ip, lsr #16
    strh    lr, [r1]
    strh    ip, [r1,#2]
    add     r10, r10, #2
    b       1b
3:
    str     r10, [r3]
    pop     {r4-r11,pc}
end colNextLeaf

// Metres to collision units. Move the implicit one to bit 31, shift
// by 31 - (exponent - 127) - 7 and apply sign after truncation.
// Equal coordinates on vertical rays need only one conversion.
.macro rayCoord src, out
    mov     \out, \src, lsl #1
    mov     ip, \out, lsr #24
    mov     \out, \out, lsl #7
    orr     \out, \out, #0x80000000
    rsb     ip, ip, #151
    mov     \out, \out, lsr ip
    cmp     \src, #0
    rsbmi   \out, \out, #0
.endm
begin colRayCu
    push    {r4-r6,lr}
    mov     r6, #3
1:
    ldr     r4, [r0], #4
    ldr     r5, [r1], #4
    rayCoord r4, lr
    str     lr, [r2], #4
    cmp     r4, r5
    beq     2f
    rayCoord r5, lr
2:
    str     lr, [r3], #4
    subs    r6, r6, #1
    bne     1b
    pop     {r4-r6,pc}
end colRayCu

// Collision fallback mesh. XYZ triples are halfword-aligned. Mirror
// glVertex3v16 exactly, including sign extension of the Z word.
begin gxGroundFace
.irp off,0,4,8
    ldr     r2, [r1,#\off]
    ldrh    r3, [r2]
    ldrh    ip, [r2,#2]
    ldrsh   r2, [r2,#4]
    orr     r3, r3, ip, lsl #16
    str     r3, [r0]
    str     r2, [r0]
.endr
    bx      lr
end gxGroundFace


// Single-sided CCollision line test. Reuse vertex and normal loads,
// returning both signed 64-bit plane values only on a crossing.
begin colRayPlane
    push    {r4-r10,lr}
    ldrsh   r4, [r3]
    ldrsh   r5, [r3, #2]
    ldrsh   r6, [r3, #4]
    ldrsh   r7, [r2, #4]
    orrs    ip, r4, r5
    bne     1f
    // Horizontal roads only need Z.
    ldr     r8, [r0, #8]
    ldr     r9, [r1, #8]
    sub     r8, r8, r7
    sub     r9, r9, r7
    smull   r0, r2, r8, r6
    smull   r3, ip, r9, r6
    b       2f
1:
    ldrsh   r8, [r2]
    ldrsh   r9, [r2, #2]
    ldmia   r0, {r3,ip,lr}
    sub     r3, r3, r8
    sub     ip, ip, r9
    sub     lr, lr, r7
    smull   r0, r2, r3, r4
    smlal   r0, r2, ip, r5
    smlal   r0, r2, lr, r6
    ldmia   r1, {r1,r3,r10}
    sub     r1, r1, r8
    sub     lr, r3, r9
    sub     r10, r10, r7
    smull   r3, ip, r1, r4
    smlal   r3, ip, lr, r5
    smlal   r3, ip, r10, r6
2:
    // s0 > 0 and s1 <= 0. Unsigned low halves only matter at high == 0.
    cmp     r2, #0
    blt     3f
    orrs    r1, r0, r2
    beq     3f
    cmp     ip, #0
    bgt     3f
    blt     4f
    cmp     r3, #0
    bne     3f
4:
    ldr     r1, [sp, #32]
    stmia   r1, {r0,r2,r3,ip}
    mov     r0, #1
    pop     {r4-r10,pc}
3:
    mov     r0, #0
    pop     {r4-r10,pc}
end colRayPlane
