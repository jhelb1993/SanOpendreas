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

@ Finite binary32 magnitudes sort like unsigned integers. Preserve signed zero.
begin trafficSteer
    bic ip,r0,#0x80000000
    cmp ip,r1
    andhi r0,r0,#0x80000000
    orrhi r0,r0,r1
    bx lr
end trafficSteer

@ CCarCtrl stopping gaps are 3, 4, 6 or 7 metres. Adding two is exact.
begin trafficTarget
    cmp r0,r1
    movlo r0,#0
    bxlo lr
    mov ip,r1,lsl #8
    cmp ip,#0x80000000
    ldrlo ip,=0x40a00000        @ 3 -> 5
    addhs ip,r1,#0x400000      @ 4 -> 6, 6 -> 8
    mov r1,r1,lsl #8
    cmp r1,#0xe0000000
    ldreq ip,=0x41100000        @ 7 -> 9
    cmp r0,ip
    bhs 1f
    ldr ip,=0x3ccccccd          @ crawl at min(cruise, .025)
    cmp r3,ip
    movhi r3,ip
1:
    cmp r2,r3
    movlo r0,r2
    movhs r0,r3
    bx lr
end trafficTarget
.ltorg

@ Signed throttle/brake step, including transitions through zero.
@ r0 = speed, r1 = signed target delta, r2 = maximum step magnitude.
begin trafficSignedAdvance
    bic ip,r1,#0x80000000
    cmp ip,r2
    andhi r1,r1,#0x80000000
    orrhi r1,r1,r2
    b __aeabi_fadd
end trafficSignedAdvance

@ Advance kinematic cars with asymmetric deceleration / acceleration limits.
begin trafficAdvance
    push {r4,lr}
    mov r4,r2
    cmp r1,#0
    ldrmi ip,=0xbba3d70a        @ -.005
    ldrpl ip,=0x3b449ba6        @  .003
    cmp r1,ip
    movhi r1,ip
    bl __aeabi_fadd
    cmp r0,#0
    movmi r0,#0
    cmp r0,r4
    movhi r0,r4
    pop {r4,pc}
end trafficAdvance
.ltorg

@ Only positive forward speed can exceed the nonnegative braking threshold.
begin trafficBrake
    cmp r0,r1
    movlo r0,#1
    bxlo lr
    cmp r2,r3
    movgt r0,#1
    movle r0,#0
    bx lr
end trafficBrake
