.syntax unified
.cpu arm946e-s
.arm
.section .text.vehPlaneLiftScale,"ax",%progbits
.balign 4
.global vehPlaneLiftScale
.type vehPlaneLiftScale,%function
@ Q24. Fade lift between 6.25 and 18.75 m/s and beyond 0.375 rad incidence.
@ The smaller of the speed and incidence limits determines available lift.
vehPlaneLiftScale:
    subs r0,r0,#0x200000
    movmi r0,#0
    cmp r0,#0x400000
    movgt r0,#0x400000
    rsbs r1,r1,#0xe00000
    movmi r1,#0
    cmp r0,r1,lsr #1
    movgt r0,r1,lsr #1
    lsl r0,r0,#2
    bx lr
.size vehPlaneLiftScale,.-vehPlaneLiftScale

.section .text.vehPlaneSlew,"ax",%progbits
.balign 4
.global vehPlaneSlew
.type vehPlaneSlew,%function
@ Signed Q12 speed or bank. Approach target by at most r2 per update.
vehPlaneSlew:
    sub r1,r1,r0
    cmp r1,r2
    movgt r1,r2
    rsb r2,r2,#0
    cmp r1,r2
    movlt r1,r2
    add r0,r0,r1
    bx lr
.size vehPlaneSlew,.-vehPlaneSlew
