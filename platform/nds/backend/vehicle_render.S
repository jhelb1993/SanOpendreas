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


// GX port, contiguous right/forward/up rows, position, view origin.
// Preserve binary32 subtraction before truncating the translation.
begin gxVehicleBody
    push    {r4-r8,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    mov     r8, #3
1:
    ldr     r0, [r5]
    bl      .LsendQ12
    ldr     r0, [r5,#8]
    bl      .LsendQ12
    ldr     r0, [r5,#4]
    eor     r0, r0, #0x80000000
    bl      .LsendQ12
    add     r5, r5, #12
    subs    r8, r8, #1
    bne     1b
.irp offset,0,8,4
    ldr     r0, [r6,#\offset]
    ldr     r1, [r7,#\offset]
    bl      __aeabi_fsub
.if \offset == 4
    eor     r0, r0, #0x80000000
.endif
    bl      .LsendQ12
.endr
    pop     {r4-r8,pc}

// Convert a finite binary32 component directly to signed GX Q12.
// The implicit leading one is placed in bit 31. Register shifts >= 32
// discard tiny values, including signed zero and subnormals.
.LsendQ12:
    mov     r1, r0, lsl #1
    lsr     r1, r1, #24
    rsb     r1, r1, #146
    lsl     r2, r0, #8
    orr     r2, r2, #0x80000000
    lsr     r2, r2, r1
    cmp     r0, #0
    rsbmi   r2, r2, #0
    str     r2, [r4]
    bx      lr

end gxVehicleBody

// Q24 coefficient times positive Q24 scale, truncated toward zero.
// The squashed column uses scale * 3 with two extra fractional bits.
.macro send_scaled scale,shift
    cmp     ip, #0
    rsbmi   ip, ip, #0
    umull   r4, r5, ip, \scale
    lsr     r5, r5, \shift
    rsbmi   r5, r5, #0
    str     r5, [r0]
.endm

// port, spin and steer packed as Q12 (sin low, cos high), signed Q24
// scale (negative for burst tyres), pointer to three Q12 translations.
begin gxVehicleWheel
    push    {r4-r7}
    ldr     r7, [sp,#16]
    cmp     r3, #0
    rsbmi   r3, r3, #0
    addmi   r6, r3, r3, lsl #1
    lslpl   r6, r3, #2
    // Rx(spin) * Rz(steer), followed by local mesh scale.
    asr     ip, r2, #16
    lsl     ip, ip, #12
    send_scaled r3,4
    lsl     ip, r2, #16
    asr     ip, ip, #4
    send_scaled r3,4
    mov     ip, #0
    str     ip, [r0]
    smultb  ip, r1, r2
    rsb     ip, ip, #0
    send_scaled r3,4
    smultt  ip, r1, r2
    send_scaled r3,4
    lsl     ip, r1, #16
    asr     ip, ip, #4
    send_scaled r6,6
    smulbb  ip, r1, r2
    send_scaled r3,4
    smulbt  ip, r1, r2
    rsb     ip, ip, #0
    send_scaled r3,4
    asr     ip, r1, #16
    lsl     ip, ip, #12
    send_scaled r6,6
    ldmia   r7, {r1-r3}
    str     r1, [r0]
    str     r2, [r0]
    str     r3, [r0]
    pop     {r4-r7}
    bx      lr
end gxVehicleWheel

// Filter parts in draw order. r2 holds enabled extras in the low byte
// and the hidden rotor speed class above it. The stack carries the
// damaged-mesh mask and the output byte array (one index per survivor).
begin gxVehicleParts
    push    {r4-r10,lr}
    ldr     r4, [sp,#32]
    ldr     r5, [sp,#36]
    mov     r6, #0
    mov     r7, #0
    tst     r2, #128
    orreq   r2, r2, #255
1:
    cmp     r6, r1
    movhs   r0, r7
    pophs   {r4-r10,pc}
    ldrb    r8, [r0,#12]
    ldrb    r9, [r0,#11]
    cmp     r8, #0
    beq     2f
    tst     r8, r2
    beq     4f
2:
    cmp     r9, r2, lsr #8
    beq     4f
    ldrb    r8, [r0,#6]
    cmp     r8, #2
    blo     3f
    beq     4f
    ldrb    r9, [r3,r8]
    ldrb    r10,[r0,#7]
    cmp     r9, #2
    beq     4f
    cmp     r10,#0
    beq     3f
    mov     ip, #1
    // Remaining states are OK (0) or damaged (1).
    tst     r4, ip, lsl r8
    addne   ip, ip, r9
    cmp     ip, r10
    bne     4f
3:
    strb    r6, [r5,r7]
    add     r7, r7, #1
4:
    add     r6, r6, #1
    add     r0, r0, #112
    b       1b
end gxVehicleParts
