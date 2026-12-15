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

@ Segment endpoints and output bounds are signed triples in collision units.
begin colSegmentBounds
    push {r4,r5}
.irp offset,0,4,8
    ldr r4,[r0,#\offset]
    ldr r5,[r1,#\offset]
    cmp r4,r5
    strle r4,[r2,#\offset]
    strle r5,[r3,#\offset]
    strgt r5,[r2,#\offset]
    strgt r4,[r3,#\offset]
.endr
    pop {r4,r5}
    bx lr
end colSegmentBounds

@ Return the number of misses before the first overlapping primitive.
@ Keep inclusive bounds and source order, even when a contact moves CJ.
.macro axis kind, off, lo, hi
.ifc \kind,box
    ldrsh r2,[r0,#(\off+6)]
    ldrsh r3,[r0,#\off]
.else
.ifc \kind,sphere
    ldrsh r3,[r0,#\off]
    add r2,r3,lr
    sub r3,r3,lr
.else
    ldr r2,[ip,#(52+2*\off)]
    ldr r3,[ip,#(40+2*\off)]
.endif
.endif
    cmp r2,\lo
    cmpge \hi,r3
    blt 2f
.endm
.macro scan name,kind,stride
begin \name
    cmp r1,#0
    moveq r0,#0
    bxeq lr
    push {r4-r10,lr}
    ldm r2,{r4-r6}
    ldm r3,{r7-r9}
    mov r10,#0
1:
.ifc \kind,sphere
    ldrh lr,[r0,#6]
.endif
.ifc \kind,focus
    ldr ip,[r0]
.endif
.ifc \kind,building
    ldrh r2,[r0,#38]
    mov ip,r0
    cmp r2,#0
    bne 2f
.endif
    axis \kind,0,r4,r7
    axis \kind,2,r5,r8
    axis \kind,4,r6,r9
    b 3f
2:
    add r0,r0,#\stride
    add r10,r10,#1
    cmp r10,r1
    blo 1b
3:
    mov r0,r10
    pop {r4-r10,pc}
end \name
.endm
scan colSkipBoxes,box,16
scan colSkipSpheres,sphere,12
scan colSkipFocus,focus,4
scan colSkipBuildings,building,64
