.syntax unified
.cpu arm946e-s
.arm
.section .text.vehHeliRange2,"ax",%progbits
.balign 4
.global vehHeliRange2
.type vehHeliRange2,%function
@ XY displacement in Q12. Return Q24 squared distance for the DS sqrt unit.
vehHeliRange2:
    smull r2,r3,r0,r0
    smlal r2,r3,r1,r1
    mov r0,r2
    mov r1,r3
    bx lr
.size vehHeliRange2,.-vehHeliRange2

.section .text.vehHeliAdvance,"ax",%progbits
.balign 4
.global vehHeliAdvance
.type vehHeliAdvance,%function
@ Scale XY by an unsigned Q16 travel fraction. Clamp Z independently.
@ Round both signs towards zero to keep the step inside the requested radius.
vehHeliAdvance:
.irp off,0,4
    ldr r3,[r0,#\off]
    cmp r3,#0
    rsblt r3,r3,#0
    umull ip,r3,r1,r3
    lsr ip,ip,#16
    orr ip,ip,r3,lsl #16
    rsblt ip,ip,#0
    str ip,[r0,#\off]
.endr
    ldr r3,[r0,#8]
    cmp r3,r2
    movgt r3,r2
    cmn r3,r2
    rsblt r3,r2,#0
    str r3,[r0,#8]
    bx lr
.size vehHeliAdvance,.-vehHeliAdvance
