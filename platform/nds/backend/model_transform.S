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


// Wide model bounds may exceed the signed 32-bit square-root input.
begin worldCenterD2
    ldmia   r0, {r2,r3,ip}
    smull   r0, r1, r2, r2
    smlal   r0, r1, r3, r3
    smlal   r0, r1, ip, ip
    bx      lr
end worldCenterD2

// Apply hinge yaw before scale. The second basis coefficient is unchanged.
begin worldDoorMatrix
    push    {r4-r9,lr}
    ldr     r4, [sp,#28]
    ldr     r5, [sp,#32]
    rsb     r6, r5, #0
.irp k,12,18,24
    ldrsh   r7, [r1,#\k]
    ldrsh   r8, [r1,#(\k+4)]
    ldrsh   r9, [r1,#(\k+2)]
    smulbb  ip, r7, r4
    smulbb  lr, r8, r4
    smlabb  ip, r8, r5, ip
    smlabb  lr, r7, r6, lr
    asr     ip, ip, #12
    asr     lr, lr, #12
    lsl     ip, ip, r2
    lsl     r9, r9, r2
    lsl     lr, lr, r2
    str     ip, [r0]
    str     r9, [r0]
    str     lr, [r0]
.endr
    ldmia   r1, {r4-r6}
    ldmia   r3, {r7-r9}
    sub     r4, r4, r7
    sub     r6, r6, r9
    sub     r5, r8, r5
    str     r4, [r0]
    str     r6, [r0]
    str     r5, [r0]
    pop     {r4-r9,pc}
end worldDoorMatrix
