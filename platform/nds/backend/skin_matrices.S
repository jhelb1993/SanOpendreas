.syntax unified
.arm

// r0 world, r1 inverse bind, r2 node IDs, r3 count, stack: GX port, optional remap.
// Each LDM feeds four writes to the SAME register. STM would hit other ports.
.macro upload ptr
.rept 3
    ldmia   \ptr!, {r8-r11}
    str     r8, [r4]
    str     r9, [r4]
    str     r10, [r4]
    str     r11, [r4]
.endr
.endm

.macro skin name, base, packed, remap
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
    cmp     r3, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldr     r4, [sp, #36]
.if \remap
    ldr     r5, [sp, #40]
.endif
    mov     r6, #30
    mov     r7, #\base
1:
    ldrb    ip, [r2], #1
    str     r7, [r4, #-20]     // MATRIX_RESTORE
.if !\packed
    add     lr, ip, ip, lsl #1
    add     lr, r1, lr, lsl #4
.endif
.if \remap
    ldrb    ip, [r5, ip]
.endif
    add     ip, ip, ip, lsl #1
    add     ip, r0, ip, lsl #4
    upload  ip
.if \packed
    upload  r1
.else
    upload  lr
.endif
    str     r6, [r4, #-24]     // MATRIX_STORE
    sub     r6, r6, #1
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r11,pc}
.size \name, .-\name
.endm
skin gxSkinParts, 14, 1, 0
skin gxSkinPeds, 6, 0, 0
skin gxRemapPeds, 6, 0, 1
