.syntax unified
.cpu arm946e-s
.arm
.section .text.vehHoistSwing,"ax",%progbits
.balign 4
.global vehHoistSwing
.type vehHoistSwing,%function
@ Q12 [x,y,vx,vy]. Semi-implicit pendulum step with Q12 dt, g*dt/L
@ and damping. The caller bounds swing and resets teleports.
vehHoistSwing:
    push {r4-r7}
.irp axis,0,4
    ldr r4,[r0,#\axis]
    ldr r5,[r0,#(8+\axis)]
    smull r6,r7,r4,r2
    lsr r6,r6,#12
    orr r6,r6,r7,lsl #20
    sub r5,r5,r6
    smull r6,r7,r5,r3
    lsr r5,r6,#12
    orr r5,r5,r7,lsl #20
    str r5,[r0,#(8+\axis)]
    smull r6,r7,r5,r1
    lsr r6,r6,#12
    orr r6,r6,r7,lsl #20
    add r4,r4,r6
    str r4,[r0,#\axis]
.endr
    pop {r4-r7}
    bx lr
.size vehHoistSwing,.-vehHoistSwing

.section .text.vehHookDistance2,"ax",%progbits
.balign 4
.global vehHookDistance2
.type vehHookDistance2,%function
@ Signed Q12 displacements within 4 metres, squared distance Q24.
vehHookDistance2:
    mul r3,r0,r0
    mla r3,r1,r1,r3
    mla r0,r2,r2,r3
    bx lr
.size vehHookDistance2,.-vehHookDistance2
