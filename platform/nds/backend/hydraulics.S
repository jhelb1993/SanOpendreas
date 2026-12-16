.syntax unified
.cpu arm946e-s
.arm
.section .text.vehHydraulicStep,"ax",%progbits
.balign 4
.global vehHydraulicStep
.type vehHydraulicStep,%function
@ r0 actual FL/RL/FR/RR, r1 scripted targets, r2 manual wheel bits,
@ r3 maximum travel per tick. Return raised wheels and changed wheels << 4.
vehHydraulicStep:
    push {r4-r6,lr}
    mov ip,#0
.irp i,0,1,2,3
    ldrb r4,[r0,#\i]
    cmp r2,#0
    ldrbeq r5,[r1,#\i]
    beq 1f
    tst r2,#(1<<\i)
    moveq r5,#0
    movne r5,#255
1:
    subs r6,r5,r4
    orrne ip,ip,#(16<<\i)
    cmp r6,r3
    addgt r5,r4,r3
    cmn r6,r3
    sublt r5,r4,r3
    cmp r5,#0
    orrne ip,ip,#(1<<\i)
    strb r5,[r0,#\i]
.endr
    mov r0,ip
    pop {r4-r6,pc}
.size vehHydraulicStep,.-vehHydraulicStep
