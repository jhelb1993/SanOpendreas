// ARM946E-S. The scan keeps admission priority separate from draw order.
.syntax unified
.arm
.section .text.worldSortVisible,"ax",%progbits
.balign 4
.global worldSortVisible
.type worldSortVisible,%function
// Vis* base, unsigned count. Once admission is over, prefix the 18-bit
// priority with (tier, HD before LOD). No scratch buffer or recursion.
worldSortVisible:
    cmp     r1, #2
    bxlo    lr
    push    {r4-r11,lr}
    add     r1, r1, r1, lsl #1
    add     r1, r0, r1, lsl #2       // end
    mov     r2, r0
1:
    ldrb    r3, [r2,#6]
    ldr     ip, [r2,#8]
    orr     ip, ip, r3, lsl #18
    str     ip, [r2,#8]
    add     r2, r2, #12
    cmp     r2, r1
    blo     1b

    // Shell sort, descending. Skip stores when already in order.
    adr     r2, .Lgaps
2:
    ldrh    r3, [r2],#2
    add     r4, r0, r3               // first entry with a predecessor
    cmp     r4, r1
    bhs     2b
    mov     r5, r4
3:
    sub     r6, r5, r3
    ldr     r9, [r5,#8]
    ldr     ip, [r6,#8]
    cmp     ip, r9
    bhs     5f
    ldmia   r5, {r7,r8}
4:
    ldmia   r6, {r10,r11}
    add     lr, r6, r3
    stmia   lr, {r10,r11,ip}
    cmp     r6, r4
    blo     6f
    sub     lr, r6, r3
    ldr     ip, [lr,#8]
    cmp     ip, r9
    movlo   r6, lr
    blo     4b
6:
    stmia   r6, {r7-r9}
5:
    add     r5, r5, #12
    cmp     r5, r1
    blo     3b
    cmp     r3, #12
    bne     2b
    pop     {r4-r11,pc}
.size worldSortVisible, .-worldSortVisible
.Lgaps:
    .hword 301*12,132*12,57*12,23*12,10*12,4*12,12

.section .text.worldPolygonLimit,"ax",%progbits
.balign 4
.global worldPolygonLimit
.type worldPolygonLimit,%function
// budget, triangle count, Vis flags (1 retained, 2 inside), newcomer margin.
// Signed inclusive limit, also used to decide when to read polygon RAM.
worldPolygonLimit:
    tst     r2, #2
    subne   r0, r0, #65
    bxne    lr
    tst     r2, #1
    subeq   r0, r0, r3
    sub     r0, r0, r1, lsr #1
    rsb     r1, r1, #1984           // reserve 64 slots even without culling
    cmp     r0, r1
    movgt   r0, r1
    bx      lr
.size worldPolygonLimit, .-worldPolygonLimit
