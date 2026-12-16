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

@ RoadLight[8 bytes] and PathNode share a Q3 xyz prefix. Match the deck
@ (lamp 1..9 m above road) before the 20 m horizontal distance check.
begin trafficSignalNear
    cmp r1,#0
    moveq r0,#0
    bxeq lr
    push {r4-r7,lr}
    ldrsh r4,[r2]
    ldrsh r5,[r2,#2]
    ldrsh r6,[r2,#4]
1:
    ldrsh r3,[r0,#4]
    sub r3,r3,r6
    sub r3,r3,#8
    cmp r3,#64
    bhi 2f
    ldrsh r2,[r0]
    sub r2,r2,r4
    add ip,r2,#160
    cmp ip,#320
    bhi 2f
    ldrsh r3,[r0,#2]
    sub r3,r3,r5
    add ip,r3,#160
    cmp ip,#320
    bhi 2f
    smulbb r7,r2,r2
    smlabb r7,r3,r3,r7
    cmp r7,#25600
    movls r0,#1
    popls {r4-r7,pc}
2:
    add r0,r0,#8
    subs r1,r1,#1
    bne 1b
    mov r0,#0
    pop {r4-r7,pc}
end trafficSignalNear

@ CPathFind::SwitchRoadsOffInArea. r3 = box count * 2 + graph kind.
@ Read the original flags for every node. Newer boxes override older ones.
begin trafficApplyPaths
    cmp r1,#0
    bxeq lr
    push {r4-r11,lr}
    and r4,r3,#1
    rsb r5,r4,#2
    mov r3,r3,lsr #1
    rsb r3,r3,r3,lsl #3
    add r3,r2,r3,lsl #1
1:
    ldrb r6,[r0,#15]
    mov r7,r3
    ldrsh r8,[r0]
    ldrsh r9,[r0,#2]
    ldrsh r10,[r0,#4]
2:
    cmp r7,r2
    beq 4f
    sub r7,r7,#14
    ldrb r11,[r7,#12]
    cmp r11,r4
    bne 2b
.macro pathAxis reg,lo,hi
    ldrsh ip,[r7,#\lo]
    cmp \reg,ip
    blt 2b
    ldrsh ip,[r7,#\hi]
    cmp \reg,ip
    bgt 2b
.endm
    pathAxis r8,0,6
    pathAxis r9,2,8
    pathAxis r10,4,10
    ldrb ip,[r7,#13]
    cmp ip,#1
    biceq r6,r6,r5
    orrhi r6,r6,r5
4:
    strb r6,[r0,#14]
    add r0,r0,#16
    subs r1,r1,#1
    bne 1b
    pop {r4-r11,pc}
end trafficApplyPaths
