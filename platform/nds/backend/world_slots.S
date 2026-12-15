// World model table. Layout and states checked in world.cpp.
.syntax unified
.arm
.equ SLOT_BYTES, 72
.equ STATE, 2
.equ LAST_USE, 24
.equ PRIORITY, 28
.equ READ_SIZE, 36
.equ READ_DONE, 40
.equ TEX_IDS, 48
.macro begin name
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
.endm

// First free slot or -1.
begin worldFreeSlot
    mov     r2, #0
1:
    cmp     r2, r1
    mvnhs   r0, #0
    bxhs    lr
    ldrb    ip, [r0,#STATE]
    add     r0, r0, #SLOT_BYTES
    cmp     ip, #0
    moveq   r0, r2
    bxeq    lr
    add     r2, r2, #1
    b       1b
.size worldFreeSlot, .-worldFreeSlot

// Select the closest read in the requested phase. Stable signed priority,
// including negative road priorities and an initial INT_MAX candidate.
.macro select name, skip
begin \name
    push    {r4-r6,lr}
    mov     r2, #0
    mvn     r3, #0
    mov     r4, #0
1:
    cmp     r2, r1
    bhs     3f
    ldrb    ip, [r0,#STATE]
    cmp     ip, #1
    bne     2f
    ldr     r5, [r0,#READ_DONE]
    ldr     r6, [r0,#READ_SIZE]
    cmp     r5, r6
    \skip   2f
    ldr     ip, [r0,#PRIORITY]
    cmp     r3, #0
    cmppl   ip, r4
    movlt   r3, r2
    movlt   r4, ip
2:
    add     r0, r0, #SLOT_BYTES
    add     r2, r2, #1
    b       1b
3:
    mov     r0, r3
    pop     {r4-r6,pc}
.size \name, .-\name
.endm
select worldReadSlot, bhs
select worldParseSlot, bne

// Return ready count in the low half and reading/loading in the high half.
begin worldSlotCounts
    mov     r2, #0
    cmp     r1, #0
    beq     2f
1:
    ldrb    ip, [r0,#STATE]
    add     r0, r0, #SLOT_BYTES
    cmp     ip, #3
    addeq   r2, r2, #1
    sub     ip, ip, #1
    cmp     ip, #2
    addlo   r2, r2, #65536
    subs    r1, r1, #1
    bne     1b
2:
    mov     r0, r2
    bx      lr
.size worldSlotCounts, .-worldSlotCounts

// slots, count, frame, last drawn frame, steady view.
// Older use wins, then larger distance. Keep the first exact tie.
begin worldEvictionSlot
    push    {r4-r10,lr}
    ldr     r4, [sp,#32]
    mov     r5, #0
    mvn     r6, #0
1:
    cmp     r5, r1
    bhs     5f
    ldrb    ip, [r0,#STATE]
    cmp     ip, #3
    blo     4f
    ldr     r9, [r0,#LAST_USE]
    ldr     r10, [r0,#PRIORITY]
    sub     lr, r2, r9
    cmp     lr, #1
    bls     4f
    cmp     ip, #3
    bne     2f
    cmp     r9, r3
    beq     4f
    cmp     r4, #0
    beq     2f
    cmp     lr, #3
    bhi     2f
    cmp     r10, #1024
    blt     4f
2:
    cmp     r6, #0
    bmi     3f
    cmp     r9, r7
    bhi     4f
    blo     3f
    cmp     r10, r8
    ble     4f
3:
    mov     r6, r5
    mov     r7, r9
    mov     r8, r10
4:
    add     r0, r0, #SLOT_BYTES
    add     r5, r5, #1
    b       1b
5:
    mov     r0, r6
    pop     {r4-r10,pc}
.size worldEvictionSlot, .-worldEvictionSlot

// slots, count, texture table. Keep the first queued texture belonging to
// the highest-priority loading model. Staged textures have their own budget.
begin worldQueuedTexture
    push    {r4-r10,lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mvn     r7, #0
    mvn     r8, #0x80000000
1:
    subs    r5, r5, #1
    bmi     3f
    ldrb    ip, [r4,#STATE]
    cmp     ip, #2
    bne     2f
    ldr     r9, [r4,#PRIORITY]
    cmp     r9, r8
    bge     2f
    mov     r0, r6
    add     r1, r4, #TEX_IDS
    ldrb    r2, [r4,#3]
    mov     r3, #1
    bl      worldTexturePending
    cmp     r0, #0
    movge   r7, r0
    movge   r8, r9
2:
    add     r4, r4, #SLOT_BYTES
    b       1b
3:
    mov     r0, r7
    pop     {r4-r10,pc}
.size worldQueuedTexture, .-worldQueuedTexture
