.syntax unified
.cpu arm946e-s
.arm

@ CPhysical::ApplyGravity / ApplyMoveSpeed. 16/60 in Q12 is 1092.
.section .text.propIntegrate,"ax",%progbits
.balign 4
.global propIntegrate
.type propIntegrate,%function
propIntegrate:
    push {r4-r8,lr}
    ldmia r1,{r3-r5}
    mov ip,#42
    mul r6,ip,r2
    sub r5,r5,r6
    str r5,[r1,#8]
    mov ip,#1088
    add ip,ip,#4
    mul ip,r2,ip
    mul r3,ip,r3
    mul r4,ip,r4
    mul r5,ip,r5
    ldmia r0,{r6-r8}
    add r6,r6,r3,asr #12
    add r7,r7,r4,asr #12
    add r8,r8,r5,asr #12
    stmia r0,{r6-r8}
    pop {r4-r8,pc}
.size propIntegrate,.-propIntegrate

@ Return incoming normal speed. Keep the damped tangent and bounce at
@ 3/8 speed above 1.25 m/s. Suppress tiny bounces at resting contacts.
.section .text.propBounce,"ax",%progbits
.balign 4
.global propBounce
.type propBounce,%function
propBounce:
    push {r4-r9,lr}
    ldmia r0,{r3-r5}
    ldmia r1,{r6-r8}
    mul ip,r6,r3
    mla ip,r7,r4,ip
    mla ip,r8,r5,ip
    rsbs ip,ip,#0
    movle r0,#0
    pople {r4-r9,pc}
    mov ip,ip,asr #12
    mov r1,r2
    cmp ip,#320
    addhi r1,r1,#1536
    mul r9,r1,ip
    mov r9,r9,asr #12
.macro axis v,n
    mul \v,r2,\v
    mla \v,\n,r9,\v
    add \v,\v,#2048
    mov \v,\v,asr #12
.endm
    axis r3,r6
    axis r4,r7
    axis r5,r8
    stmia r0,{r3-r5}
    mov r0,ip
    pop {r4-r9,pc}
.size propBounce,.-propBounce
