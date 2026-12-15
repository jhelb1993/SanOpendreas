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

@ r0 = top centre pixel, r1 = half widths, r2 = RadarMarch, r3 = radius.
@ Existing ITCM row functions consume r0-r3 and the four stacked arguments.
begin radarDisc
    push {r4-r11,lr}
    sub sp,sp,#20
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r7,r3
    rsb r8,r3,#0
    add ip,r6,#24
    ldm ip,{r0-r3}
    stm sp,{r0-r3}
    ldr r9,[r6,#8]
    ldr r10,[r6,#12]
    ldr r11,[r6,#16]
1:
    cmp r7,#0
    rsbmi ip,r7,#0
    movpl ip,r7
    ldrb ip,[r5,ip]
    rsb r0,ip,#0
    mul r1,r0,r10
    mul r2,r7,r11
    sub r1,r1,r2
    mul r2,r0,r11
    mla r3,r7,r10,r2
    smull r0,r2,r9,r1
    mov r0,r0,lsr #12
    orr r0,r0,r2,lsl #20
    smull r1,r2,r9,r3
    mov r1,r1,lsr #12
    orr r1,r1,r2,lsl #20
    ldm r6,{r2,r3}
    add r0,r0,r2
    add r1,r1,r3
    ldr r2,=(3000 << 12)
    add r0,r0,r2
    sub r1,r2,r1
    ldr lr,[r6,#20]
    smulwb r2,r0,lr
    smulwb r3,r1,lr
    sub r0,r4,ip,lsl #1
    add r1,ip,ip
    add r1,r1,#1
    ldr ip,[r6,#40]
    blx ip
    add r4,r4,#512
    subs r7,r7,#1
    cmp r7,r8
    bge 1b
    add sp,sp,#20
    pop {r4-r11,pc}
end radarDisc
.ltorg

@ Scan six-byte MapPoint records up to the first point inside the circle.
begin radarSkipPoints
    push {r4-r8,lr}
    ldm r2,{r4-r6}
    mul r7,r6,r6
    mov r8,#0
    cmp r1,#0
    beq 3f
1:
    ldrsh r2,[r0]
    sub r2,r2,r4
    add ip,r2,r6
    cmp ip,r6,lsl #1
    bhi 2f
    ldrsh r3,[r0,#2]
    sub r3,r3,r5
    add ip,r3,r6
    cmp ip,r6,lsl #1
    bhi 2f
    mul ip,r2,r2
    mla lr,r3,r3,ip
    cmp lr,r7
    blo 3f
2:
    add r8,r8,#1
    add r0,r0,#6
    cmp r8,r1
    blo 1b
3:
    mov r0,r8
    pop {r4-r8,pc}
end radarSkipPoints

@ Project an in-range integer point using Q8 origin and Q16 pixels/metre.
@ The caller limits reach to 41 pixels. Truncate Q24 towards zero.
begin radarPoint
    push {r4-r6,lr}
    ldm r0,{r3-r6}
    rsb r1,r3,r1,lsl #8
    rsb r2,r4,r2,lsl #8
    mul r3,r1,r5
    mla r0,r2,r6,r3
    mul r4,r1,r6
    mul r3,r2,r5
    sub r1,r3,r4
.irp reg,r0,r1
    cmp \reg,#0
    addmi \reg,\reg,#0x1000000
    submi \reg,\reg,#1
    mov \reg,\reg,asr #24
.endr
    pop {r4-r6,pc}
end radarPoint
