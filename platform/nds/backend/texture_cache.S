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

// Same ASCII fold as ds::fnv1a, including bytes outside the Latin alphabet.
.macro fold char, tmp
    sub     \tmp, \char, #65
    cmp     \tmp, #25
    addls   \char, \char, #32
.endm
begin textureHash
    ldr     r1, =0x811c9dc5
    ldr     r2, =0x01000193
1:
    ldrb    r3, [r0], #1
    cmp     r3, #0
    moveq   r0, r1
    bxeq    lr
    fold    r3, ip
    eor     r3, r1, r3
    mul     r1, r2, r3
    b       1b
end textureHash
.ltorg

// Compare at most 32 bytes. Never read a name from the payload offset.
begin textureDirectoryIndex
    push    {r4-r7,lr}
    mov     r3, #0
1:
    cmp     r3, r1
    bge     4f
    mov     r4, #0
2:
    ldrb    r5, [r0, r4]
    ldrb    r6, [r2, r4]
    fold    r5, r7
    fold    r6, ip
    cmp     r5, r6
    bne     3f
    cmp     r5, #0
    moveq   r0, r3
    popeq   {r4-r7,pc}
    add     r4, r4, #1
    cmp     r4, #32
    blo     2b
3:
    add     r0, r0, #40
    add     r3, r3, #1
    b       1b
4:
    mvn     r0, #0
    pop     {r4-r7,pc}
end textureDirectoryIndex

// The name hash is usually enough to reject an entry. Check dictionary
// ownership and state only on a hash match.
begin worldTextureIndex
    push    {r4-r6,lr}
    mov     r4, #0
    // Skip four hashes per iteration. On a candidate, inspect the
    // dictionary ID and state in order, including hash collisions.
    bic     r5, r1, #3
1:
    cmp     r4, r5
    bhs     2f
    ldr     ip, [r0]
    ldr     r6, [r0,#28]
    cmp     ip, r3
    cmpne   r6, r3
    beq     2f
    ldr     ip, [r0,#56]
    ldr     r6, [r0,#84]
    cmp     ip, r3
    cmpne   r6, r3
    beq     2f
    add     r0, r0, #112
    add     r4, r4, #4
    b       1b
2:
    cmp     r4, r1
    bhs     4f
    ldr     ip, [r0]
    cmp     ip, r3
    ldrheq  ip, [r0,#4]
    cmpeq   ip, r2
    bne     3f
    ldrb    ip, [r0,#8]
    cmp     ip, #0
    movne   r0, r4
    popne   {r4-r6,pc}
3:
    add     r4, r4, #1
    add     r0, r0, #28
    tst     r4, #3
    beq     1b
    b       2b
4:
    mvn     r0, #0
    pop     {r4-r6,pc}
end worldTextureIndex

// Return a cache hit, or the complement of the first free index.
// A full cache returns ~count. A generic dictionary may satisfy any car.
begin vehicleTextureIndex
    push    {r4-r7,lr}
    ldr     r7, [sp, #20]
    mov     r4, #0
    mov     r5, r1
1:
    cmp     r4, r1
    mvnhs   r0, r5
    pophs   {r4-r7,pc}
    ldrb    r6, [r0, #10]
    cmp     r6, #0
    bne     2f
    cmp     r5, r1
    moveq   r5, r4
    b       3f
2:
    ldr     r6, [r0, #4]
    cmp     r6, r2
    bne     3f
    ldr     r6, [r0]
    cmp     r6, r3
    cmpne   r6, r7
    moveq   r0, r4
    popeq   {r4-r7,pc}
3:
    add     r0, r0, #24
    add     r4, r4, #1
    b       1b
end vehicleTextureIndex

begin textureStateIndex
    mov     ip, #0
    push    {lr}
1:
    cmp     ip, r1
    mvnhs   r0, #0
    pophs   {pc}
    ldrb    lr, [r0], r2
    cmp     lr, r3
    moveq   r0, ip
    popeq   {pc}
    add     ip, ip, #1
    b       1b
end textureStateIndex

// Oldest unreferenced READY entry. Preserve first-index ties even at UINT_MAX.
begin worldTextureLru
    push    {r4-r6,lr}
    mvn     r2, #0
    mov     r3, #0
    mvn     r4, #0
1:
    cmp     r3, r1
    movhs   r0, r2
    pophs   {r4-r6,pc}
    ldrb    r5, [r0, #8]
    ldrh    r6, [r0, #6]
    cmp     r5, #3
    cmpeq   r6, #0
    bne     2f
    ldr     r5, [r0, #24]
    cmn     r2, #1
    beq     3f
    cmp     r5, r4
    bhs     2f
3:
    mov     r2, r3
    mov     r4, r5
2:
    add     r0, r0, #28
    add     r3, r3, #1
    b       1b
end worldTextureLru

// Low halfword READY, high halfword FAILED.
begin worldTextureCounts
    mov     r2, #0
    cmp     r1, #0
    beq     2f
    add     r0, r0, #8
1:
    ldrb    r3, [r0], #28
    cmp     r3, #3
    addeq   r2, r2, #1
    cmp     r3, #4
    addeq   r2, r2, #65536
    subs    r1, r1, #1
    bne     1b
2:
    mov     r0, r2
    bx      lr
end worldTextureCounts

// First queued (1), or queued/staged (1..2), among the model's own IDs.
begin worldTexturePending
    push    {r4,lr}
1:
    subs    r2, r2, #1
    mvnmi   r0, #0
    popmi   {r4,pc}
    ldrh    ip, [r1], #2
    add     r4, ip, #1
    cmp     r4, #65536
    beq     1b
    rsb     r4, ip, ip, lsl #3
    add     r4, r0, r4, lsl #2
    ldrb    r4, [r4, #8]
    sub     r4, r4, #1
    cmp     r4, r3
    bhs     1b
    mov     r0, ip
    pop     {r4,pc}
end worldTexturePending

// State zero means duplicate detection during staging. A ready-state
// filter is used when resolving material registers during list compilation.
.macro material name, stride, hash, state
begin \name
    push    {r4-r6,lr}
    ldr     r6, [sp, #16]
1:
    subs    r2, r2, #1
    movmi   r0, #0
    popmi   {r4-r6,pc}
.if \stride == 20
    ldrb    r4, [r1], #1
    cmp     r4, #255
    beq     1b
    add     r4, r4, r4, lsl #2
.else
    ldrh    r4, [r1], #2
    add     ip, r4, #1
    cmp     ip, #65536
    beq     1b
.if \stride == 28
    rsb     r4, r4, r4, lsl #3
.else
    add     r4, r4, r4, lsl #1
    lsl     r4, r4, #1
.endif
.endif
    add     r4, r0, r4, lsl #2
    ldr     r5, [r4, #\hash]
    cmp     r5, r3
    bne     1b
    cmp     r6, #0
    ldrbne  r5, [r4, #\state]
    cmpne   r5, r6
    bne     1b
    mov     r0, r4
    pop     {r4-r6,pc}
end \name
.endm
material worldMaterial, 28, 0, 8
material vehicleMaterial, 24, 4, 10
material pedMaterial, 20, 0, 4

// MSB first so CLZ selects the lowest staged slot. Skip whole empty
// groups, retaining the caller's inclusive start within the first word.
begin worldNextUpload
    mov     r3, r2, lsr #5
    cmp     r3, r1
    mvnhs   r0, #0
    bxhs    lr
    and     r2, r2, #31
    mvn     ip, #0
    mov     ip, ip, lsr r2
1:
    ldr     r2, [r0,r3,lsl #2]
    ands    r2, r2, ip
    bne     2f
    add     r3, r3, #1
    mvn     ip, #0
    cmp     r3, r1
    blo     1b
    mvn     r0, #0
    bx      lr
2:
    clz     r0, r2
    add     r0, r0, r3, lsl #5
    bx      lr
end worldNextUpload
