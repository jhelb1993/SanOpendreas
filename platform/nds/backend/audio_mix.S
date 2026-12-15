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

@ CAESoundManager. Convert dB to the existing 449-entry quarter-dB table.
@ Floor((db+100)*8) plus one, shifted right, rounds half steps upward.
begin audioDbGain
    ldr ip,=0xc2c80000
    cmp r0,ip
    movhs r0,#0
    bxhs lr
    ldr ip,=0x41400000
    cmp r0,ip
    bge 2f
    push {r4,lr}
    mov r4,r1
    ldr r1,=0x42c80000
    bl __aeabi_fadd
    mov r0,r0,lsl #1
    mov ip,r0,lsr #24
    rsb ip,ip,#155
    mov r0,r0,lsl #7
    orr r0,r0,#0x80000000
    mov r0,r0,lsr ip
    add r0,r0,#1
    bic r0,r0,#1
    ldrh r0,[r4,r0]
    pop {r4,pc}
2:
    add r1,r1,#896
    ldrh r0,[r1]
    bx lr
end audioDbGain
.ltorg

@ DS stereo pan clamps to [0,127] before truncation.
begin audioPan
    cmp r0,#0
    movle r0,#0
    bxle lr
    ldr ip,=0x42fe0000
    cmp r0,ip
    movhs r0,#127
    bxhs lr
    mov r0,r0,lsl #1
    mov ip,r0,lsr #24
    rsb ip,ip,#158
    mov r0,r0,lsl #7
    orr r0,r0,#0x80000000
    mov r0,r0,lsr ip
    bx lr
end audioPan
.ltorg

@ Low half: available channels. High half: stop, including reserved ones.
begin audioChannelMasks
    push {r4-r6,lr}
    mov r4,#1
    mov r5,#0
    cmp r1,#0
    moveq r0,r2
    popeq {r4-r6,pc}
1:
    ldrsb r6,[r0],#1
    cmp r6,#0
    blt 2f
    tst r2,r4
    mov ip,#1
    tstne r3,ip,lsl r6
    bicne r2,r2,r4
    orreq r5,r5,r4
2:
    mov r4,r4,lsl #1
    subs r1,r1,#1
    bne 1b
    orr r0,r2,r5,lsl #16
    pop {r4-r6,pc}
end audioChannelMasks

@ Sum raw gains for the limiter. Sound offsets are checked in service().
@ Args: sounds, selected IDs, count, output u16[], master dB, paused, table.
begin audioMixGains
    push {r4-r10,lr}
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r7,r3
    mov r8,#0
    ldr r9,[sp,#36]
    ldr r10,[sp,#32]
    cmp r6,#0
    beq 3f
1:
    ldrb r0,[r5],#1
    mov r1,#84
    mla r2,r0,r1,r4
    cmp r9,#0
    beq 2f
    ldrh ip,[r2,#32]
    tst ip,#16
    moveq r0,#0
    beq 4f
2:
    ldr r0,[r2,#52]
    mov r1,r10
    bl __aeabi_fadd
    ldr r1,[sp,#40]
    bl audioDbGain
4:
    strh r0,[r7],#2
    add r8,r8,r0
    subs r6,r6,#1
    bne 1b
3:
    mov r0,r8
    pop {r4-r10,pc}
end audioMixGains

@ Pack active and physical voice counts into the low two bytes.
begin audioVoiceCounts
    mov r2,#0
    cmp r1,#0
    beq 2f
1:
    ldrb ip,[r0,#75]
    ldrsb r3,[r0,#74]
    cmp ip,#0
    addne r2,r2,#1
    add r0,r0,#84
    beq 3f
    cmp r3,#0
    addge r2,r2,#256
3:
    subs r1,r1,#1
    bne 1b
2:
    mov r0,r2
    bx lr
end audioVoiceCounts
