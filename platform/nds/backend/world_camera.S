.syntax unified
.arm
.section .text.worldCameraBasis,"ax",%progbits
.balign 4
.global worldCameraBasis
.type worldCameraBasis,%function
// Cam*, sinYaw, cosYaw, sinPitch, cosPitch. Negate before Q12 shift.
worldCameraBasis:
    push    {r4-r6,lr}
    ldr     ip, [sp,#16]
    rsb     r4, r1, #0
    mul     r5, r4, ip
    mul     r6, r2, ip
    asr     r5, r5, #12
    asr     r6, r6, #12
    strh    r5, [r0,#12]
    strh    r6, [r0,#14]
    rsb     lr, r3, #0
    strh    lr, [r0,#16]
    strh    r2, [r0,#20]
    strh    r1, [r0,#22]
    mov     lr, #0
    strh    lr, [r0,#24]
    mul     r5, r4, r3
    mul     r6, r2, r3
    asr     r5, r5, #12
    asr     r6, r6, #12
    strh    r5, [r0,#28]
    strh    r6, [r0,#30]
    strh    ip, [r0,#32]
    pop     {r4-r6,pc}
.size worldCameraBasis, .-worldCameraBasis

.section .text.worldCameraEqual,"ax",%progbits
.balign 4
.global worldCameraEqual
.type worldCameraEqual,%function
// Compare only cache key fields. Ignore fourth lanes and secants.
.macro compare op, offset
    \op     r2, [r0,#\offset]
    \op     r3, [r1,#\offset]
    cmp     r2, r3
    bne     1f
.endm
worldCameraEqual:
    compare ldr, 0
    compare ldr, 4
    compare ldr, 8
    compare ldr, 12
    compare ldrh, 16
    compare ldr, 20
    compare ldrh, 24
    compare ldr, 28
    compare ldrh, 32
    compare ldr, 40
    compare ldr, 44
    compare ldr, 52
    mov     r0, #1
    bx      lr
1:
    mov     r0, #0
    bx      lr
.size worldCameraEqual, .-worldCameraEqual
