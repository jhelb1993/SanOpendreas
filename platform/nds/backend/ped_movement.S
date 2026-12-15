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

@ Positive weights sort by binary32 bits. Only changing slots need a
@ soft-float addition. A falling weight can cross zero before clamping.
begin pedApproach
    cmp r0,r1
    bxeq lr
    push {r4,lr}
    mov r4,r1
    movlo r1,r2
    blo 1f
    eor r1,r2,#0x80000000
    bl __aeabi_fadd
    cmp r0,r4
    movlt r0,r4
    pop {r4,pc}
1:
    bl __aeabi_fadd
    cmp r0,r4
    movgt r0,r4
    pop {r4,pc}
end pedApproach

@ CPlayerPed::SetRealMoveAnim. Emit the active clip mask in source order.
begin pedWeights
    push {r4-r10,lr}
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r7,#1
    mov r8,#0
    ldr r9,=0x3c23d70a           @ .01f
1:
    ldr r0,[r4]
    ldr r1,[r5],#4
    cmp r0,r1
    beq 2f
    mov r2,r6
    bl pedApproach
    str r0,[r4]
2:
    cmp r0,r9
    orrgt r8,r8,r7
    add r4,r4,#4
    mov r7,r7,lsl #1
    cmp r7,#128
    blo 1b
    mov r0,r8
    pop {r4-r10,pc}
end pedWeights
.ltorg

@ First maximum wins ties. Bit 2 permits phase sync above .05f.
begin pedCycle
    ldm r0,{r1-r3}
    mov r0,#0
    cmp r2,r1
    movgt r0,#1
    movgt r1,r2
    cmp r3,r1
    movgt r0,#2
    movgt r1,r3
    ldr ip,=0x3d4ccccd
    cmp r1,ip
    orrgt r0,r0,#4
    bx lr
end pedCycle
.ltorg

@ Turn through the shortest arc. Preserve the C++ rounding at both wraps.
begin pedTurn
    push {r4-r6,lr}
    mov r4,r0
    mov r5,r2
    ldr r6,=0x40490fdb           @ pi
    cmp r0,r1
    beq 2f
    eor r0,r0,#0x80000000
    bl __aeabi_fadd
    bl .Lwrap
    bic r1,r0,#0x80000000
    cmp r1,r5
    andhi r0,r0,#0x80000000
    orrhi r0,r0,r5
    mov r1,r4
    bl __aeabi_fadd
2:
    bl .Lwrap
    pop {r4-r6,pc}
.Lwrap:
    bic r1,r0,#0x80000000
    cmp r1,r6
    bxls lr
    @ A non-finite heading or a value too large for a turn to change
    @ must not spin in the wrap loop.
    cmp r1,#0x4d000000
    movhs r0,#0
    bxhs lr
    push {r4,lr}
3:
    ldr r1,=0x40c90fdb
    cmp r0,#0
    orrpl r1,r1,#0x80000000
    bl __aeabi_fadd
    bic r1,r0,#0x80000000
    cmp r1,r6
    bhi 3b
    pop {r4,pc}
end pedTurn
.ltorg
