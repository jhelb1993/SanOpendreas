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


// General blend (fast single and normalized pair paths use animPoseWorld).
// locals, weights, count, bone, zeroed q[4], zeroed signed 64-bit t[3].
begin pedBlendLocal
    push    {r4-r11,lr}
    rsb     r3, r3, r3, lsl #3
    lsl     r3, r3, #2
    mov     r4, #0
    ldr     r5, [sp,#36]
    ldr     r6, [sp,#40]
1:
    subs    r2, r2, #1
    poplt   {r4-r11,pc}
    ldr     r7, [r1],#4
    ldr     r8, [r0],#4
    cmp     r7, #0
    ble     1b
    add     r8, r8, r3
    mov     r9, r7
    cmp     r4, #0
    moveq   r4, r8
    beq     2f
    ldr     ip, [r4]
    ldr     lr, [r8]
    smull   r10, r11, ip, lr
.irp k,4,8,12
    ldr     ip, [r4,#\k]
    ldr     lr, [r8,#\k]
    smlal   r10, r11, ip, lr
.endr
    cmp     r11, #0
    rsblt   r9, r7, #0
2:
.irp k,0,4,8,12
    ldr     ip, [r8,#\k]
    ldr     lr, [r5,#\k]
    mul     ip, r9, ip
    add     lr, lr, ip, asr #12
    str     lr, [r5,#\k]
.endr
.irp k,0,1,2
    ldr     ip, [r8,#(16+4*\k)]
    ldr     r10, [r6,#(8*\k)]
    ldr     r11, [r6,#(8*\k+4)]
    smlal   r10, r11, ip, r7
    str     r10, [r6,#(8*\k)]
    str     r11, [r6,#(8*\k+4)]
.endr
    b       1b
end pedBlendLocal

// (sum * reciprocal) >> 36. Keep both cross terms for tiny weight sums.
begin pedBlendTranslation
    push    {r4-r7}
.rept 3
    ldmia   r0!, {r4,r5}
    umull   r6, r7, r4, r2
    mla     r7, r4, r3, r7
    mla     r7, r5, r2, r7
    asr     r7, r7, #4
    str     r7, [r1],#4
.endr
    pop     {r4-r7}
    bx      lr
end pedBlendTranslation

// Resolve display list colour patches once per lighting change.
begin pedPatchWords
    push    {r4-r5}
    ldr     r4, [sp,#8]
1:
    subs    r4, r4, #1
    poplt   {r4-r5}
    bxlt    lr
    ldrb    ip, [r1],#1
    ldrh    r5, [r2],#2
    ldr     ip, [r0,ip,lsl #5]
    add     ip, ip, r5, lsl #2
    str     ip, [r3],#4
    b       1b
end pedPatchWords

// Missing tracks use the bind quaternion and the translation from the
// bind matrix. Copy consecutive missing nodes in one pass. At entry the
// first track is known to be absent and count is positive.
// r0 = output, r1 = bindQ, r2 = bindLocal, r3 = sequences, stack = count.
begin animCopyBindRun
    push    {r4-r10,lr}
    ldr     lr, [sp,#32]
    add     r2, r2, #36
    mov     ip, #0
1:
    ldmia   r1!, {r4-r7}
    ldmia   r2, {r8-r10}
    add     ip, ip, #1
    stmia   r0!, {r4-r10}
    add     r2, r2, #48
    cmp     ip, lr
    bhs     2f
    ldr     r4, [r3,ip,lsl #2]
    cmp     r4, #0
    beq     1b
2:
    mov     r0, ip
    pop     {r4-r10,pc}
end animCopyBindRun
