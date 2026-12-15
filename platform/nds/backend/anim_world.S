// Parent-first 4x3 composition. Keep the hierarchy and pose cursors in
// callee-saved registers across the existing fixed-point math routines.
.syntax unified
.arm
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// r4 nodes, r5 remaining, r6 world base, r7 destination, r0 local.
// A root has no parent and needs an exact 48-byte copy.
.macro compose
    ldrsh   r1, [r4], #4
    mov     r2, r7
    cmp     r1, #0
    blt     1f
    add     r1, r1, r1, lsl #1
    add     r1, r6, r1, lsl #4
    bl      animMatMul
    b       2f
1:
.rept 3
    ldmia   r0!, {r1,r3,ip,lr}
    stmia   r2!, {r1,r3,ip,lr}
.endr
2:
    add     r7, r7, #48
    subs    r5, r5, #1
.endm

// nodes, count, world, first Local[], optional second Local[], first weight.
// Stack holds one local matrix and, only for a pair, one blended Local.
begin animPoseWorld
    cmp     r1, #0
    bxle    lr
    push    {r4-r11,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r2
    mov     r8, r3
    ldr     r9, [sp,#36]
    ldr     r10, [sp,#40]
    sub     sp, sp, #52
    cmp     r9, #0
    subne   sp, sp, #32
3:
    cmp     r9, #0
    moveq   r11, r8
    beq     4f
    add     r11, sp, #48
    mov     r0, r11
    mov     r1, r8
    mov     r2, r9
    mov     r3, r10
    bl      animBlendPair
    add     r9, r9, #28
4:
    mov     r0, r11
    mov     r1, sp
    bl      animRotation
    add     r0, r11, #16
    ldmia   r0, {r1-r3}
    add     ip, sp, #36
    stmia   ip, {r1-r3}
    mov     r0, sp
    add     r8, r8, #28
    compose
    bne     3b
    cmp     r9, #0
    addne   sp, sp, #32
    add     sp, sp, #52
    pop     {r4-r11,pc}
.size animPoseWorld, .-animPoseWorld

// nodes, count, world, local bind matrices
begin animBindWorld
    cmp     r1, #0
    bxle    lr
    push    {r4-r8,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r2
    mov     r8, r3
3:
    mov     r0, r8
    add     r8, r8, #48
    compose
    bne     3b
    pop     {r4-r8,pc}
.size animBindWorld, .-animBindWorld

// inverse bind, world, output skin palette, count
begin animSkinWorld
    cmp     r3, #0
    bxle    lr
    push    {r4-r8,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
1:
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    bl      animMatMul
    add     r4, r4, #48
    add     r5, r5, #48
    add     r6, r6, #48
    subs    r7, r7, #1
    bne     1b
    pop     {r4-r8,pc}
.size animSkinWorld, .-animSkinWorld
