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

@ Q12 sines and their Q24 products have at most 24 significant bits.
@ Include the hidden 1 in the mantissa, so add exponent minus one.
.macro emit value,frac
    and r2,\value,#0x80000000
    cmp \value,#0
    rsbmi \value,\value,#0
    clz r3,\value
    mov \value,\value,lsl r3
    mov \value,\value,lsr #8
    rsbne r3,r3,#(157-\frac)
    addne \value,\value,r3,lsl #23
    orr \value,\value,r2
    str \value,[r1],#4
.endm

begin cameraTrig
    push {r4,lr}
    mov r4,#4
1:
    ldr ip,[r0],#4
    emit ip,12
    subs r4,r4,#1
    bne 1b
    pop {r4,pc}
end cameraTrig

@ Row vectors in SA (x,y,z) or GL (x,z,-y). Convert the products once.
begin cameraSky
    mov r2,#1
    b .Lbasis
end cameraSky
begin cameraListener
    mov r2,#0
.Lbasis:
    push {r4-r9}
    mov r8,r2
    ldm r0,{r4-r7}              @ sinYaw, cosYaw, sinPitch, cosPitch
    mov ip,r5
    emit ip,12
    tst r8,#1
    movne ip,#0
    moveq ip,r4
    emit ip,12
    tst r8,#1
    rsbne ip,r4,#0
    moveq ip,#0
    emit ip,12
    rsb r4,r4,#0
    mov r9,r7
1:
    mul ip,r4,r6
    emit ip,24
    mul r0,r5,r6
    tst r8,#1
    moveq ip,r0
    movne ip,r9,lsl #12
    emit ip,24
    tst r8,#1
    moveq ip,r9,lsl #12
    rsbne ip,r0,#0
    emit ip,24
    tst r8,#2
    orr r8,r8,#2
    rsb r9,r6,#0
    mov r6,r7
    beq 1b
    pop {r4-r9}
    bx lr
end cameraListener

@ Truncate player-relative GL translation to s20.12 (floattof32).
begin cameraTranslation
    push {r4,lr}
.irp src,r1,r2,r3
    mov ip,\src,lsl #1
    mov r4,ip,lsr #24
    rsb r4,r4,#146
    mov ip,ip,lsl #7
    orr ip,ip,#0x80000000
    mov ip,ip,lsr r4
    cmp \src,#0
    rsbmi ip,ip,#0
    str ip,[r0],#4
.endr
    pop {r4,pc}
end cameraTranslation
