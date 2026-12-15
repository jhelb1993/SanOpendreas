.syntax unified
.arm

// CTheZones. Input coordinates are sixteenths, zone bounds whole metres.
// Keep the first match on equal area, including shared edges.
.section .text.pedZoneAt,"ax",%progbits
.balign 4
.global pedZoneAt
.type pedZoneAt,%function
pedZoneAt:
    push    {r4-r9,lr}
    mov     r4, #0
    mvn     r5, #0x80000000
    cmp     r1, #0
    ble     2f
1:
    ldrsh   r6, [r0]
    ldrsh   r7, [r0, #4]
    cmp     r2, r6, lsl #4
    blt     3f
    cmp     r2, r7, lsl #4
    bgt     3f
    ldrsh   r8, [r0, #2]
    ldrsh   r9, [r0, #6]
    cmp     r3, r8, lsl #4
    blt     3f
    cmp     r3, r9, lsl #4
    bgt     3f
    sub     r7, r7, r6
    sub     r9, r9, r8
    mul     ip, r7, r9
    cmp     ip, r5
    movlt   r4, r0
    movlt   r5, ip
3:
    add     r0, r0, #24
    subs    r1, r1, #1
    bne     1b
2:
    mov     r0, r4
    pop     {r4-r9,pc}
.size pedZoneAt, .-pedZoneAt

// DPED node word 3 contains link count, width, flags and padding.
// Nearest-node queries also consider isolated nodes. Spawns need a link.
.macro nodes name, linked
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
.if \linked
    tst     ip, #255
    beq     3f
.endif
    tst     ip, #0x20000
    orreq   r2, r2, r3
3:
    lsl     r3, r3, #1
    subs    r1, r1, #1
    bne     1b
2:
    mov     r0, r2
    bx      lr
.size \name, .-\name
.endm
nodes pedOpenMask, 0
nodes pedSpawnMask, 1

// Reject open nodes outside a conservative XY query box before soft-float
// scoring. Input mask has at most 32 nodes. Do not visit the spawn sampler.
.section .text.pedNearMask,"ax",%progbits
.balign 4
.global pedNearMask
.type pedNearMask,%function
pedNearMask:
    push    {r4-r8,lr}
    ldmia   r2, {r4-r7}
    mov     r2, #1
    mov     r3, #0
1:
    tst     r1, #1
    beq     2f
    ldrsh   r8, [r0]
    ldrsh   ip, [r0,#2]
    sub     r8, r8, r4
    sub     ip, ip, r5
    cmp     r8, r6
    cmpls   ip, r7
    orrls   r3, r3, r2
2:
    add     r0, r0, #16
    lsl     r2, r2, #1
    lsrs    r1, r1, #1
    bne     1b
    mov     r0, r3
    pop     {r4-r8,pc}
.size pedNearMask, .-pedNearMask

@ Search a word-aligned BFS queue, four uint16_t IDs per iteration.
@ XOR each pair with the repeated target. Either zero half is a hit.
.section .text.pedRouteSeen,"ax",%progbits
.balign 4
.global pedRouteSeen
.type pedRouteSeen,%function
pedRouteSeen:
    orr     r2, r2, r2, lsl #16
1:
    cmp     r1, #4
    blo     2f
    ldmia   r0!, {r3,ip}
    eor     r3, r3, r2
    eor     ip, ip, r2
    cmp     r3, #65536
    cmpcs   ip, #65536
    blo     4f
    lsls    r3, r3, #16
    movsne  r3, ip, lsl #16
    beq     4f
    sub     r1, r1, #4
    b       1b
2:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    ldrh    r3, [r0], #2
    cmp     r3, r2, lsr #16
    subne   r1, r1, #1
    bne     2b
4:
    mov     r0, #1
    bx      lr
.size pedRouteSeen, .-pedRouteSeen
