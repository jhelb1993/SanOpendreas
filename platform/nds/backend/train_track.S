.syntax unified
.cpu arm946e-s
.arm
.section .text.vehRailSegment,"ax",%progbits
.balign 4
.global vehRailSegment
.type vehRailSegment,%function
@ Last TrackNode whose unsigned half-metre distance is <= r2.
@ r0 = nodes, r1 = nonzero count. The first node starts at zero.
vehRailSegment:
    mov ip,#0
1:
    add r3,ip,r1
    lsr r3,r3,#1
    cmp r3,ip
    moveq r0,ip
    bxeq lr
    add r3,r0,r3,lsl #3
    ldrh r3,[r3,#6]
    cmp r3,r2
    add r3,ip,r1
    movls ip,r3,lsr #1
    movhi r1,r3,lsr #1
    b 1b
.size vehRailSegment,.-vehRailSegment

.section .text.vehRailLerp,"ax",%progbits
.balign 4
.global vehRailLerp
.type vehRailLerp,%function
@ Interpolate signed eighth-metre XYZ between r0 and r1.
@ r2 is a Q16 fraction, r3 receives metres in Q19.
vehRailLerp:
    push {r4,r5}
.irp i,0,2,4
    ldrsh r4,[r0,#\i]
    ldrsh r5,[r1,#\i]
    sub r5,r5,r4
    lsl r4,r4,#16
    mla ip,r2,r5,r4
    str ip,[r3],#4
.endr
    pop {r4,r5}
    bx lr
.size vehRailLerp,.-vehRailLerp
