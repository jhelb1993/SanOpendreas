.syntax unified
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

// Build the part palette in first-use order across geometries. Slot 14
// is the entity matrix. The 16 bone slots descend from 30 to 15.
begin skinCollectSlots
    push    {r4-r7,lr}
    ldr     r4, [sp, #20]
    ldr     r5, [sp, #24]
    cmp     r3, #0
    beq     3f
1:
    ldrb    r6, [r2], #1
    cmp     r6, r5
    bhs     4f
    ldrb    r7, [r1, r6]
    cmp     r7, #14
    bne     2f
    cmp     r4, #16
    bhs     4f
    rsb     r7, r4, #30
    strb    r6, [r0, r4]
    strb    r7, [r1, r6]
    add     r4, r4, #1
2:
    subs    r3, r3, #1
    bne     1b
3:
    mov     r0, r4
    pop     {r4-r7,pc}
4:
    mvn     r0, #0
    pop     {r4-r7,pc}
end skinCollectSlots

// Gather inverse bind matrices into the same order as the GX palette.
begin skinCopyBinds
    cmp     r3, #0
    bxeq    lr
    push    {r4-r9}
1:
    ldrb    ip, [r2], #1
    add     ip, ip, ip, lsl #1
    add     ip, r1, ip, lsl #4
.rept 2
    ldmia   ip!, {r4-r9}
    stmia   r0!, {r4-r9}
.endr
    subs    r3, r3, #1
    bne     1b
    pop     {r4-r9}
    bx      lr
end skinCopyBinds

// Stable counting sort on the first vertex's dominant bone. Invalid
// vertex/bone and missing skins use bucket zero. Triangle IDs are u16.
.macro key
    ldrh    ip, [r4], #6
    cmp     ip, r2
    ldrblo  ip, [r1, ip]
    movhs   ip, #0
    cmp     ip, #64
    movhs   ip, #0
    add     ip, sp, ip, lsl #1
.endm
begin skinSortTriangles
    cmp     r3, #0
    bxeq    lr
    push    {r4-r8,lr}
    ldr     r8, [sp, #24]
    cmp     r1, #0
    beq     4f
    sub     sp, sp, #128
    mov     r4, sp
    mov     r5, #0
    mov     r6, #32
1:
    str     r5, [r4], #4
    subs    r6, r6, #1
    bne     1b
    mov     r4, r0
    mov     r6, r3
1:
    key
    ldrh    r7, [ip]
    add     r7, r7, #1
    strh    r7, [ip]
    subs    r6, r6, #1
    bne     1b
    mov     r4, sp
    mov     r6, #64
2:
    ldrh    r7, [r4]
    strh    r5, [r4], #2
    add     r5, r5, r7
    subs    r6, r6, #1
    bne     2b
    mov     r4, r0
    mov     r6, #0
3:
    key
    ldrh    r7, [ip]
    add     r5, r8, r7, lsl #1
    add     r7, r7, #1
    strh    r7, [ip]
    strh    r6, [r5]
    add     r6, r6, #1
    cmp     r6, r3
    blo     3b
    add     sp, sp, #128
    pop     {r4-r8,pc}
4:
    mov     r6, #0
5:
    strh    r6, [r8], #2
    add     r6, r6, #1
    cmp     r6, r3
    blo     5b
    pop     {r4-r8,pc}
end skinSortTriangles

// r0 packed XYZ, r1 geometry header. No coordinate narrowing until GX.
.macro unpack
    ldrsh   r4, [r0], #2
    ldrsh   r5, [r0], #2
    ldrsh   r6, [r0], #2
    ldrsb   ip, [r1, #9]
    add     r7, r1, #12
    ldmia   r7, {r7-r9}
    rsbs    lr, ip, #0
    addle   r4, r7, r4, lsl ip
    addle   r5, r8, r5, lsl ip
    addle   r6, r9, r6, lsl ip
    addgt   r4, r7, r4, asr lr
    addgt   r5, r8, r5, asr lr
    addgt   r6, r9, r6, asr lr
.endm

// AAPCS returns packed XY and Z in r0:r1 as one u64.
begin skinPosition
    push    {r4-r9,lr}
    unpack
    lsl     r0, r4, #16
    lsr     r0, r0, #16
    orr     r0, r0, r5, lsl #16
    lsl     r1, r6, #16
    lsr     r1, r1, #16
    pop     {r4-r9,pc}
end skinPosition

begin vehiclePosition
    push    {r4-r9,lr}
    unpack
    asr     r4, r4, r2
    asr     r5, r5, r2
    asr     r6, r6, r2
    stmia   r3, {r4-r6}
    pop     {r4-r9,pc}
end vehiclePosition

// Standing pose lift. Round each transformed term independently as mulf32.
begin skinLowestZ
    push    {r4-r11,lr}
    ldr     r10, [sp, #36]
    ldrh    r11, [r1]
    cmp     r11, #0
    beq     3f
1:
    unpack
    mov     ip, #0
    cmp     r2, #0
    ldrbne  ip, [r2], #1
    ldr     r7, [sp, #40]
    cmp     ip, r7
    movhs   ip, #0
    add     ip, ip, ip, lsl #1
    add     ip, r3, ip, lsl #4
    ldr     lr, [ip, #44]
.macro zProduct coord,off
    ldr     r7, [ip, #\off]
    smull   r8, r9, \coord, r7
    add     lr, lr, r8, lsr #12
    add     lr, lr, r9, lsl #20
.endm
    zProduct r4,8
    zProduct r5,20
    zProduct r6,32
    cmp     lr, r10
    movlt   r10, lr
    subs    r11, r11, #1
    bne     1b
3:
    mov     r0, r10
    pop     {r4-r11,pc}
end skinLowestZ

// CJ uses bind coordinates directly. The exponent and offset are common
// to all vertices, so decode the minimum only once.
begin skinBindLowestZ
    ldrh    r3, [r1]
    cmp     r3, #0
    moveq   r0, r2
    bxeq    lr
    push    {r4,lr}
    add     r0, r0, #4
    ldrsh   r4, [r0], #6
    subs    r3, r3, #1
    beq     2f
1:
    ldrsh   ip, [r0], #6
    cmp     ip, r4
    movlt   r4, ip
    subs    r3, r3, #1
    bne     1b
2:
    ldrsb   ip, [r1, #9]
    ldr     r0, [r1, #20]
    rsbs    r3, ip, #0
    addle   r0, r0, r4, lsl ip
    addgt   r0, r0, r4, asr r3
    cmp     r0, r2
    movgt   r0, r2
    pop     {r4,pc}
end skinBindLowestZ

// Two signed texture coordinates scaled to 12.4 and clamped to s16.
begin skinTexcoord
    push    {r4-r6,lr}
    ldrsh   r4, [r0]
    ldrsh   r5, [r0, #2]
    mul     ip, r4, r1
    mul     r6, r5, r2
    rsbs    r0, r3, #0
    asrle   r4, ip, r3
    asrle   r5, r6, r3
    lslgt   r4, ip, r0
    lslgt   r5, r6, r0
    mov     r1, #0x8000
    sub     r1, r1, #1
    mvn     r2, r1
.irp coord,r4,r5
    cmp     \coord, r1
    movgt   \coord, r1
    cmp     \coord, r2
    movlt   \coord, r2
.endr
    lsl     r0, r4, #16
    lsr     r0, r0, #16
    orr     r0, r0, r5, lsl #16
    pop     {r4-r6,pc}
end skinTexcoord
