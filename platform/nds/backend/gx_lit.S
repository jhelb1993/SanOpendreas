// Map and vehicle vertices. ARM946E-S, ordinary RAM only.
// Args: previous XY/Z, XY, Z, builder, UV, colour or normal, textured,
// lastColour (null for vehicle normals). See gxlist.cpp for builder offsets.
.syntax unified
.arm
.section .itcm.text.gxLitVertex,"ax",%progbits
.balign 4
.global gxLitVertex
.type gxLitVertex,%function
gxLitVertex:
    push    {r3-r11,lr}
    mov     r10, r2
    bl      gxSkinEncode
    mov     r9, r0
    cmp     r1, #0x23
    movne   r10, #65536             // short vertex has no second word
    lsl     r11, r1, #24            // left-aligned command bytes, vertex last
    ldr     r0, [sp]
    ldrb    ip, [r0,#20]
    cmp     ip, #0
    popne   {r3-r11,pc}
    add     r1, sp, #40
    ldmia   r1, {r2-r5}             // uv, shade, textured, lastColour
    cmp     r5, #0
    beq     .Lvehicle
    ldr     lr, [r5]
    cmp     lr, r3
    beq     .Lsame
    mov     r6, r2
    lsl     r7, r3, #16
    mov     r8, #0x80000
    sub     r8, r8, #0x400
    orr     r11, r11, #0x210000
    orr     r11, r11, #0x3000
    cmp     r4, #0
    orrne   r11, r11, #0x22
    add     ip, r4, #3
    b       .Lreserve
.Lvehicle:
    mov     r7, r2
    mov     r8, r3
    orr     r11, r11, #0x210000
    cmp     r4, #0
    orrne   r11, r11, #0x2200
    add     ip, r4, #2
    b       .Lreserve
.Lsame:
    mov     r8, r2
    cmp     r4, #0
    orrne   r11, r11, #0x220000
    add     ip, r4, #1

.Lreserve:
    // r6..r9 hold the last ip parameters, r10 is the optional extra Z.
    ldmia   r0, {r1-r5}             // buffer, capacity, used, header, slots
    add     lr, r3, ip
    cmp     r10, #65536
    addlo   lr, lr, #1
    add     ip, ip, r5
    cmp     ip, #4
    addhi   lr, lr, #1
    cmp     lr, r2
    bhi     .Loverflow
    // A full old header only needs a fresh header. Otherwise merge
    // the leading command bytes and place any remainder after its params.
    cmp     r5, #4
    beq     .Lnew
    cmp     ip, #4
    bhi     .Lsplit
    rsb     r2, ip, #4
    lsl     r2, r2, #3
    lsr     r11, r11, r2
    ldr     r2, [r1,r4,lsl #2]
    orr     r2, r2, r11
    str     r2, [r1,r4,lsl #2]
    sub     r2, ip, r5
    mov     r5, ip
    mov     ip, #0                  // no header between parameters
    b       .Lparams
.Lsplit:
    sub     r2, ip, #4
    lsl     r2, r2, #3
    lsl     r2, r11, r2
    add     r4, r1, r4, lsl #2
    ldr     r1, [r4]
    orr     r2, r2, r1
    str     r2, [r4]
    ldr     r1, [r0]
.Lnew:
    sub     r2, ip, r5              // number of commands
    sub     ip, ip, #4              // commands in the new header
    sub     r4, r3, r5
    add     r4, r4, #4
    mov     r5, ip
    rsb     ip, ip, #4
    lsl     ip, ip, #3
    lsr     r11, r11, ip
    mov     ip, r5
.Lparams:
    add     r1, r1, r3, lsl #2
    mov     r3, lr
    add     r0, r0, #8
    stmia   r0, {r3-r5}
    // Unchanged map colour: only UV (optional), vertex and optional Z.
    // No lastColour write. Vehicle normals also use the two-command path.
    cmp     r2, #2
    bls     .Lvertex
    ldr     r3, [sp,#52]
    cmp     r3, #0
    ldrne   lr, [sp,#44]
    strne   lr, [r3]
    cmp     ip, #4
    streq   r11, [r1],#4
    cmp     r2, #4
    streq   r6, [r1],#4
    cmp     ip, #3
    streq   r11, [r1],#4
    str     r7, [r1],#4
.Lvertex:
    cmp     ip, #2
    streq   r11, [r1],#4
    cmp     r2, #1
    strne   r8, [r1],#4
    cmp     ip, #1
    streq   r11, [r1],#4
    str     r9, [r1],#4
    cmp     r10, #65536
    strlo   r10, [r1]
    pop     {r3-r11,pc}
.Loverflow:
    mov     ip, #1
    strb    ip, [r0,#20]
    pop     {r3-r11,pc}
.size gxLitVertex, .-gxLitVertex
