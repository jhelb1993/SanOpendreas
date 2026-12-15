// ARM946E-S. DANM key pairs and skeleton lookups.
.syntax unified
.arm
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// keys, positive frame count, stride (10/16), cursor, time.
// Return both key addresses in r0:r1. Some exporters append an invalid
// quaternion at a duplicate timestamp. Exclude it before clamping the cursor.
begin animKeyPair
    push    {r4-r8,lr}
    ldr     lr, [sp,#24]
    sub     r1, r1, #1
    mla     ip, r1, r2, r0
    cmp     r1, #0
    beq     1f
    sub     r4, ip, r2
    ldrh    r5, [ip,#8]
    ldrh    r6, [r4,#8]
    cmp     r5, r6
    bne     1f
    ldrsh   r4, [ip]
    ldrsh   r5, [ip,#2]
    ldrsh   r6, [ip,#4]
    ldrsh   r7, [ip,#6]
    smulbb  r8, r4, r4
    smlabb  r8, r5, r5, r8
    smlabb  r8, r6, r6, r8
    smlabb  r8, r7, r7, r8
    // Unsigned norm in [0,2^32]. Exactly 2^32 wraps to zero,
    // also outside the accepted range.
    sub     r8, r8, #0x400000
    cmp     r8, #0x3c00000
    subhi   ip, ip, r2
1:
    ldrb    r4, [r3]
    mla     r5, r4, r2, r0
    cmp     r5, ip
    movhi   r4, #0
    movls   r0, r5
2:
    cmp     r0, ip
    moveq   r1, r0
    beq     3f
    add     r1, r0, r2
    ldrsh   r6, [r1,#8]
    cmp     r6, lr
    movle   r0, r1
    addle   r4, r4, #1
    ble     2b
3:
    strb    r4, [r3]
    pop     {r4-r8,pc}
.size animKeyPair, .-animKeyPair

// Match every occurrence of a bone tag, retaining the last track.
begin animMapTrack
    cmp     r1, #0
    bxle    lr
1:
    ldrsh   ip, [r0,#2]
    add     r0, r0, #4
    cmp     ip, r2
    ldreq   ip, [sp]
    streq   ip, [r3]
    add     r3, r3, #4
    subs    r1, r1, #1
    bne     1b
    bx      lr
.size animMapTrack, .-animMapTrack

// Target nodes, count, source nodes, source count, byte mapping.
// Missing tags inherit the mapped parent if it precedes the child.
begin skinRemapNodes
    push    {r4-r8,lr}
    ldr     r4, [sp,#24]
    mov     r5, #0
1:
    cmp     r5, r1
    pophs   {r4-r8,pc}
    ldrsh   r6, [r0]
    ldrsh   r7, [r0,#2]
    add     r0, r0, #4
    cmp     r6, r5
    ldrblo  r6, [r4,r6]
    movhs   r6, #0
    cmp     r7, #0
    blt     3f
    mov     r8, #0
2:
    cmp     r8, r3
    bhs     3f
    add     ip, r2, r8, lsl #2
    ldrsh   ip, [ip,#2]
    cmp     ip, r7
    moveq   r6, r8
    addne   r8, r8, #1
    bne     2b
3:
    strb    r6, [r4,r5]
    add     r5, r5, #1
    b       1b
.size skinRemapNodes, .-skinRemapNodes
