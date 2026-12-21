.syntax unified
.cpu arm946e-s
.arm
.macro begin name, section=text
.section .\section\().\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm
.macro end name
.size \name, .-\name
.endm


// Motion contains Q4 eye x/y, lead dx/dy and squared lead length.
// Input r0 = motion, r1 = instance. Leave delta in r5:r6, dot in ip.
.macro project
    ldmia   r0, {r3,r4,r7,r8}
    ldmia   r1, {r5,r6}
    rsb     r5, r3, r5, asr #8
    rsb     r6, r4, r6, asr #8
    mul     ip, r5, r7
    mla     ip, r6, r8, ip
.endm

begin worldFutureD2
    push    {r4-r8,lr}
    project
    ldr     r0, [r0,#16]
    add     r0, r0, r2
    sub     r0, r0, ip, lsl #1
    pop     {r4-r8,pc}
end worldFutureD2

// Preserve the 40 m turn-around margin, shrinking it behind a moving car.
begin worldRetain, itcm.text
    add     r3, r3, #640
    mul     ip, r3, r3
    cmp     r2, ip
    movge   r0, #0
    bxge    lr
    sub     r3, r3, #256
    mul     ip, r3, r3
    cmp     r2, ip
    movlt   r0, #1
    bxlt    lr
    push    {r4-r8,lr}
    project
    mvn     r0, ip
    lsr     r0, r0, #31
    pop     {r4-r8,pc}
end worldRetain

// Reject models behind the predicted eye or already queued. At speed
// penalize lateral distance from the travel corridor, capped at 24 m.
begin worldPredictionCost
    push    {r4-r8,lr}
    mov     lr, r3
    project
    cmp     ip, #0
    ble     3f
    ldrh    r1, [r1,#30]
1:
    subs    lr, lr, #1
    blt     2f
    ldrh    ip, [r2],#8
    cmp     ip, r1
    bne     1b
3:
    mvn     r0, #0
    pop     {r4-r8,pc}
2:
    ldr     r0, [r0,#16]
    cmp     r0, #36864
    movle   r0, #0
    pople   {r4-r8,pc}
    mul     r0, r5, r8
    mul     ip, r6, r7
    subs    r0, r0, ip
    rsbmi   r0, r0, #0
    lsr     r0, r0, #10
    cmp     r0, #384
    movhi   r0, #384
    pop     {r4-r8,pc}
end worldPredictionCost

// Skip inactive slots and count pending reads in the same pass.
// Return next loading index or count, plus reads traversed in r1.
begin worldNextLoading
    mov     ip, r1
    mov     r1, #0
    add     r3, ip, ip, lsl #3
    add     r0, r0, r3, lsl #3
1:
    cmp     ip, r2
    bhs     2f
    ldrb    r3, [r0,#2]
    add     r0, r0, #72
    cmp     r3, #2
    beq     2f
    cmp     r3, #1
    addeq   r1, r1, #1
    add     ip, ip, #1
    b       1b
2:
    mov     r0, ip
    bx      lr
end worldNextLoading
