// Visibility history and linked LOD coverage. ARM946E-S, ARM state.
.syntax unified
.arm
.macro begin name, section=text
.section .\section\().\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// r0 = 512-entry table, r1 = instance. Never more than 384 insertions
// between clears. Keep the byte offset in the low 11 bits after wrapping.
.macro drawn name, insert
begin \name, itcm.text
    ldr     r2, =2654435761
    lsr     r3, r1, #2
    mul     ip, r3, r2
    lsr     ip, ip, #23
    lsl     ip, ip, #2
1:
    ldr     r2, [r0,ip]
    cmp     r2, r1
.if \insert
    bxeq    lr
    cmp     r2, #0
    streq   r1, [r0,ip]
    bxeq    lr
.else
    moveq   r0, #1
    bxeq    lr
    cmp     r2, #0
    moveq   r0, #0
    bxeq    lr
.endif
    add     ip, ip, #4
    bic     ip, ip, #2048
    b       1b
.size \name, .-\name
.ltorg
.endm
drawn worldWasDrawn, 0
drawn worldMarkDrawn, 1

// r0 = 512-entry table, r1 = XYZ, r2 = model, r3 = generation.
// Compare the entire key. Distinct instances may share a model and hash.
.macro coverage name, insert
begin \name
    push    {r4-r10,lr}
    ldmia   r1, {r4-r6}
    ldr     r7, =73856093
    ldr     r8, =19349663
    mul     ip, r7, r4
    mul     r1, r8, r5
    ldr     r7, =83492791
    ldr     r8, =2654435761
    eor     ip, ip, r1
    mul     r1, r7, r6
    mul     r9, r8, r2
    eor     ip, ip, r1
    eor     ip, ip, r9
    lsr     ip, ip, #23
    orr     r7, r2, r3, lsl #16
    mov     lr, #512
1:
    add     r1, r0, ip, lsl #4
    ldr     r8, [r1,#12]
    cmp     r3, r8, lsr #16
    bne     3f
    cmp     r7, r8
    bne     2f
    ldmia   r1, {r8-r10}
    cmp     r4, r8
    cmpeq   r5, r9
    cmpeq   r6, r10
    moveq   r0, #1
    popeq   {r4-r10,pc}
2:
    add     ip, ip, #1
    bic     ip, ip, #512
    subs    lr, lr, #1
    bne     1b
    mov     r0, #0
    pop     {r4-r10,pc}
3:
.if \insert
    stmia   r1, {r4-r7}
.endif
    mov     r0, #0
    pop     {r4-r10,pc}
.size \name, .-\name
.ltorg
.endm
coverage worldHdDrawn, 0
coverage worldMarkHd, 1

// Compare only the low 18 admission bits, keeping the first tie.
begin worldWeakestVisible
    ldr     r2, [r0,#4]
    mov     r3, #0
    lsl     r2, r2, #14
    push    {r4,lr}
    mov     r4, #1
1:
    cmp     r4, r1
    bhs     2f
    ldr     ip, [r0,#12]
    add     r0, r0, #8
    cmp     r2, ip, lsl #14
    movhi   r2, ip, lsl #14
    movhi   r3, r4
    add     r4, r4, #1
    b       1b
2:
    mov     r0, r3
    pop     {r4,pc}
.size worldWeakestVisible, .-worldWeakestVisible

// Upload the static instance's scaled 3x3 basis and relative translation.
// r0 MATRIX_MULT4x3 port, r1 instance, r2 scale exponent, r3 origin.
begin worldSubmitMatrix
    push    {r4-r8,lr}
.irp offset,12,18,24
    ldrsh   r4, [r1,#\offset]
    ldrsh   r5, [r1,#(\offset+2)]
    ldrsh   r6, [r1,#(\offset+4)]
    lsl     r4, r4, r2
    lsl     r5, r5, r2
    lsl     r6, r6, r2
    str     r4, [r0]
    str     r5, [r0]
    str     r6, [r0]
.endr
    ldmia   r1, {r4-r6}
    ldmia   r3, {r1,r7,r8}
    sub     r4, r4, r1
    sub     r6, r6, r8
    sub     r5, r7, r5
    str     r4, [r0]
    str     r6, [r0]
    str     r5, [r0]
    pop     {r4-r8,pc}
.size worldSubmitMatrix, .-worldSubmitMatrix

// Cam, Instance, model-space centre, output relative XYZ in 1/16 m.
// Rotate with signed 64-bit accumulators. Negate GL Z before truncation.
begin worldSphereCenter
    push    {r4-r10,lr}
    ldmia   r2, {r4-r6}
.macro component column, axis, negate=0
    ldrsh   r7, [r1,#(12+2*\column)]
    ldrsh   r8, [r1,#(18+2*\column)]
    smull   r9, r10, r4, r7
    ldrsh   r7, [r1,#(24+2*\column)]
    smlal   r9, r10, r5, r8
    smlal   r9, r10, r6, r7
.if \negate
    rsbs    r9, r9, #0
    rsc     r10, r10, #0
.endif
    ldr     r8, [r1,#(4*\axis)]
    ldr     ip, [r0,#(4*\axis)]
    lsr     r9, r9, #20
    orr     r9, r9, r10, lsl #12
    add     r9, r9, r8, asr #8
    sub     r9, r9, ip
    str     r9, [r3,#(4*\axis)]
.endm
    component 0,0
    component 2,1,1
    component 1,2
    pop     {r4-r10,pc}
.size worldSphereCenter, .-worldSphereCenter
