// ARM946E-S. r0/r1 = two halfword-aligned quaternion keys, r2 = Q12
// fraction in [0,4096], r3 = four signed 32-bit output components.
.syntax unified
.arm
.section .itcm.text.animLerp, "ax", %progbits
.balign 4
.global animLerp
.type animLerp, %function
animLerp:
    cmp     r2, #0
    bne     1f
    ldrsh   r1, [r0]
    ldrsh   r2, [r0, #2]
    ldrsh   ip, [r0, #4]
    ldrsh   r0, [r0, #6]
    stmia   r3!, {r1,r2,ip}
    str     r0, [r3]
    bx      lr
1:
    // A 10-byte key stride precludes aligned word loads.
    push    {r4-r10,lr}
    ldrsh   r4, [r0]
    ldrsh   r8, [r1]
    ldrsh   r5, [r0, #2]
    ldrsh   r9, [r1, #2]
    smulbb  ip, r4, r8
    ldrsh   r6, [r0, #4]
    smlabb  ip, r5, r9, ip
    ldrsh   r10, [r1, #4]
    ldrsh   r7, [r0, #6]
    ldrsh   lr, [r1, #6]
    smlabb  ip, r6, r10, ip
    rsb     r0, r2, #4096
    smlabb  ip, r7, lr, ip
    cmp     ip, #0
    rsblt   r2, r2, #0
    // (a*(4096-f) + b*signed_f) >> 12 avoids narrowing b-a.
    smulbb  r4, r4, r0
    smulbb  r5, r5, r0
    smulbb  r6, r6, r0
    smulbb  r7, r7, r0
    smlabb  r4, r8, r2, r4
    smlabb  r5, r9, r2, r5
    smlabb  r6, r10, r2, r6
    smlabb  r7, lr, r2, r7
    asr     r4, r4, #12
    asr     r5, r5, #12
    asr     r6, r6, #12
    asr     r7, r7, #12
    stmia   r3, {r4-r7}
    pop     {r4-r10,pc}
.size animLerp, .-animLerp
