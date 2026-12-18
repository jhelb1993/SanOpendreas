// Q24 reference candidates used by the ARM9 timing harness only.
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_ASMTEST)
.syntax unified
.arm
.section .text.testVectorDot,"ax",%progbits
.global testVectorDot
.type testVectorDot,%function
testVectorDot:
    push    {r4-r7}
    ldmia   r0, {r2-r4}
    ldmia   r1, {r5-r7}
    smull   r0, r1, r2, r5
    smlal   r0, r1, r3, r6
    smlal   r0, r1, r4, r7
    lsr     r0, r0, #24
    orr     r0, r0, r1, lsl #8
    pop     {r4-r7}
    bx      lr
.size testVectorDot,.-testVectorDot

.macro det a,b,c,d
    smull   r0, r1, \a, \b
    smull   r9, r10, \c, \d
    subs    r0, r0, r9
    sbc     r1, r1, r10
    lsr     r0, r0, #24
    orr     r0, r0, r1, lsl #8
    str     r0, [r2],#4
.endm
.section .text.testVectorCross,"ax",%progbits
.global testVectorCross
.type testVectorCross,%function
testVectorCross:
    push    {r4-r10,lr}
    ldmia   r0, {r3-r5}
    ldmia   r1, {r6-r8}
    det     r4,r8,r5,r7
    det     r5,r6,r3,r8
    det     r3,r7,r4,r6
    pop     {r4-r10,pc}
.size testVectorCross,.-testVectorCross
#endif
