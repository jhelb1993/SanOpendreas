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

@ PathNode coordinates are eighths of a metre. Reject short links and
@ gradients above 1:2 before doing any floating point normalization.
begin routeLink
    push {r4-r6,lr}
    ldrsh r3,[r0]
    ldrsh r4,[r1]
    ldrsh r5,[r0,#2]
    ldrsh r6,[r1,#2]
    sub r3,r3,r4
    sub r5,r5,r6
    smull r4,r6,r3,r3
    smlal r4,r6,r5,r5
    cmp r6,#0
    cmpeq r4,r2
    movlo r0,#0
    poplo {r4-r6,pc}
    ldrsh r2,[r0,#4]
    ldrsh r3,[r1,#4]
    sub r2,r2,r3
    mov r4,r4,lsr #2
    orr r4,r4,r6,lsl #30
    mul r3,r2,r2
    cmp r4,r3
    movhs r0,#1
    movlo r0,#0
    pop {r4-r6,pc}
end routeLink

@ Exact signed Q3 -> binary32. CLZ(0) is 32, yielding zero explicitly.
begin routePosition
    push {r4,lr}
    mov r4,#3
1:
    ldrsh r2,[r0],#2
    and ip,r2,#0x80000000
    cmp r2,#0
    rsbmi r2,r2,#0
    clz r3,r2
    mov r2,r2,lsl r3
    mov r2,r2,lsr #8
    rsbne r3,r3,#154
    addne r2,r2,r3,lsl #23
    orr r2,r2,ip
    str r2,[r1],#4
    subs r4,r4,#1
    bne 1b
    pop {r4,pc}
end routePosition

@ Stable insertion into a bounded list of {nonnegative d2, node index}.
begin routeInsert
    push {r4,lr}
    add r0,r0,r1,lsl #3
1:
    cmp r1,#0
    beq 2f
    ldr ip,[r0,#-8]
    cmp ip,r2
    bls 2f
    ldr r4,[r0,#-4]
    str ip,[r0]
    str r4,[r0,#4]
    sub r0,r0,#8
    sub r1,r1,#1
    b 1b
2:
    stm r0,{r2,r3}
    pop {r4,pc}
end routeInsert
