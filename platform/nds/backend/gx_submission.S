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


// Submit ordinary and chained world lists through the same DMA fence.
begin gxSubmitWorld
    cmp     r1, #0
    beq     gxSubmitLists
    cmp     r0, #0
    bxeq    lr
    ldr     r1, [r0],#4
    b       gxSubmitLists
end gxSubmitWorld

// Segment array, count, world, inverse bind. Stack: port, remap, DMA, flags.
// Keep each segment's palette upload adjacent to its synchronous list.
begin gxSubmitPedSegments
    push    {r4-r10,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    mov     r8, #0
    ldr     r9, [sp,#4+32]
1:
    cmp     r5, #0
    moveq   r0, r8
    popeq   {r4-r10,pc}
    mov     r0, r6
    mov     r1, r7
    add     r2, r4, #5
    ldrb    r3, [r4,#4]
    ldr     ip, [sp,#32]
    str     r9, [sp,#-4]!
    str     ip, [sp,#-4]!
    cmp     r9, #0
    beq     2f
    bl      gxRemapPeds
    b       3f
2:
    bl      gxSkinPeds
3:
    add     sp, sp, #8
    ldr     r0, [r4]
    mov     r1, #0
    ldr     r2, [sp,#40]
    ldr     r3, [sp,#44]
    bl      gxSubmitLists
    ldrh    ip, [r4,#30]
    add     r4, r4, #32
    sub     r5, r5, #1
    add     r8, r8, ip
    b       1b
end gxSubmitPedSegments
