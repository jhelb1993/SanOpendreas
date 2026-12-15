.syntax unified
.arm

// Eight stable entries, each {u16 model, padding, s32 key}. A full queue
// can reject a worse key before searching for duplicate models.
.section .text.streamWant,"ax",%progbits
.balign 4
.global streamWant
.type streamWant,%function
streamWant:
    push    {r4-r6,lr}
    cmp     r1, #8
    bne     1f
    ldr     ip, [r0, #60]
    cmp     r3, ip
    bge     5f
1:
    add     r4, r0, r1, lsl #3
    mov     ip, r0
2:
    cmp     ip, r4
    beq     3f
    ldrh    r5, [ip], #8
    cmp     r5, r2
    bne     2b
    ldr     r5, [ip, #-4]
    cmp     r3, r5
    bge     5f
    sub     ip, ip, #8
    b       4f
3:
    cmp     r1, #8
    subeq   ip, ip, #8
    addne   r1, r1, #1
4:
    cmp     ip, r0
    beq     6f
    ldmdb   ip, {r5,r6}
    cmp     r6, r3
    stmiagt ip, {r5,r6}
    subgt   ip, ip, #8
    bgt     4b
6:
    stmia   ip, {r2,r3}
5:
    mov     r0, r1
    pop     {r4-r6,pc}
.size streamWant, .-streamWant

// Filter a contiguous block of up to 32 road nodes, preserving index order.
// Only random spawns require a nonzero probability in the upper nibble.
.macro roads name, spawn
.section .text.\name,"ax",%progbits
.balign 4
.global \name
.type \name,%function
\name:
    mov     r2, #0
    cmp     r1, #0
    beq     2f
    mov     r3, #1
1:
    ldr     ip, [r0, #12]
    add     r0, r0, #16
    tst     ip, #0x70000
    bne     3f
.if \spawn
    tst     ip, #0xf00000
    beq     3f
.endif
    tst     ip, #255
    orrne   r2, r2, r3
3:
    lsl     r3, r3, #1
    subs    r1, r1, #1
    bne     1b
2:
    mov     r0, r2
    bx      lr
.size \name, .-\name
.endm
roads trafficOpenMask, 0
roads trafficSpawnMask, 1

// Build 32 rows of occupancy around the current streaming origin.
// r0 sectors, r1 count, r2 {left,top}, r3 zeroed row masks.
.section .text.worldSectorRows,"ax",%progbits
.balign 4
.global worldSectorRows
.type worldSectorRows,%function
worldSectorRows:
    // Return the resident sector count below the low 16 bits of the instance total.
    mov     ip, r0
    mov     r0, #0
    cmp     r1, #0
    bxeq    lr
    push    {r4-r9,lr}
    mov     r9, ip
    ldmia   r2, {r4,r5}
    mov     r8, #1
1:
    ldr     ip, [r9,#4]
    tst     ip, #0xff0000
    beq     2f
    add     r0, r0, ip, lsl #16
    add     r0, r0, #1
    ldrsh   r6, [r9]
    ldrsh   r7, [r9,#2]
    sub     r6, r6, r4
    sub     r7, r7, r5
    orr     ip, r6, r7
    cmp     ip, #32
    ldrlo   r2, [r3,r7,lsl #2]
    orrlo   r2, r2, r8, lsl r6
    strlo   r2, [r3,r7,lsl #2]
2:
    add     r9, r9, #28
    subs    r1, r1, #1
    bne     1b
    pop     {r4-r9,pc}
.size worldSectorRows, .-worldSectorRows

// r0 occupancy rows, r1 centre index (0..15), r2 ring, r3 first row.
// Return {missing columns, row} in r0:r1. Only the two edge bits
// belong to the ring on interior rows. A zero mask ends the search.
.section .text.worldSectorNextRow,"ax",%progbits
.balign 4
.global worldSectorNextRow
.type worldSectorNextRow,%function
worldSectorNextRow:
    push    {r4-r7,lr}
    sub     r4, r1, r2
    add     r5, r1, r2
    mov     ip, #1
    mov     r6, ip, lsl r4
    mov     r7, ip, lsl r5
    sub     ip, r7, r6
    orr     r6, r6, r7
    orr     r7, r7, ip
1:
    cmp     r3, r5
    movhi   r0, #0
    pophi   {r4-r7,pc}
    ldr     ip, [r0,r3,lsl #2]
    cmp     r3, r4
    cmpne   r3, r5
    moveq   r1, r7
    movne   r1, r6
    bics    ip, r1, ip
    addeq   r3, r3, #1
    beq     1b
    mov     r0, ip
    mov     r1, r3
    pop     {r4-r7,pc}
.size worldSectorNextRow, .-worldSectorNextRow

// DWLD instances: first pass counts the enabled entries and gathers
// every IPL bit. Second pass copies in file order and turns each basis
// row (x,y,z) into (x,z,-y). Config = area, IPLs, legacy v6, model count.
.section .text.worldSectorInstances,"ax",%progbits
.balign 4
.global worldSectorInstances
.type worldSectorInstances,%function
worldSectorInstances:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    push    {r4-r11,lr}
    ldmia   r3, {r4-r7}
    mov     r8, #0
    mov     r11, #0
1:
    ldrh    r9, [r0,#38]
    ldrh    r10, [r0,#36]
    cmp     r6, #0
    movne   r9, #0
    orr     r8, r8, r9, lsl #16
    cmp     r10, r4
    cmpne   r10, #13
    bne     2f
    cmp     r9, #0
    beq     3f
    tst     r9, r5
    beq     2f
3:
    add     r8, r8, #1
    cmp     r2, #0
    beq     2f
    ldmia   r0, {r3,ip,lr}
    stmia   r2, {r3,ip,lr}
    add     r11, r11, lr, asr #8
.irp off,12,18,24
    ldrh    r3, [r0,#\off]
    ldrh    ip, [r0,#(\off+2)]
    ldrh    lr, [r0,#(\off+4)]
    rsb     ip, ip, #0
    strh    r3, [r2,#\off]
    strh    lr, [r2,#(\off+2)]
    strh    ip, [r2,#(\off+4)]
.endr
    ldrh    ip, [r0,#30]
    ldr     r3, [r0,#32]
    cmp     ip, r7
    movhs   ip, #0
    strh    ip, [r2,#30]
    str     r3, [r2,#32]
    orr     r10, r10, r9, lsl #16
    str     r10, [r2,#36]
    add     r2, r2, #40
2:
    add     r0, r0, #40
    subs    r1, r1, #1
    bne     1b
    mov     r0, r8
    mov     r1, r11
    pop     {r4-r11,pc}
.size worldSectorInstances, .-worldSectorInstances
