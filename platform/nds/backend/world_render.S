// ARM946E-S. The scan keeps admission priority separate from draw order.
.syntax unified
.arm
.section .text.worldSortVisible,"ax",%progbits
.balign 4
.global worldSortVisible
.type worldSortVisible,%function
// Descending Shell sort on the band and score. Discard the three flag
// bits for comparisons, but move them together with the instance pointer.
worldSortVisible:
    cmp     r1, #2
    bxlo    lr
    push    {r4-r10,lr}
    add     r1, r0, r1, lsl #3
    adr     r2, .Lgaps
2:
    ldrh    r3, [r2],#2
    add     r4, r0, r3
    cmp     r4, r1
    bhs     2b
    mov     r5, r4
3:
    sub     r6, r5, r3
    ldr     r8, [r5,#4]
    ldr     ip, [r6,#4]
    lsl     r9, r8, #3
    cmp     r9, ip, lsl #3
    bls     5f
    ldr     r7, [r5]
4:
    ldr     r10, [r6]
    add     lr, r6, r3
    stmia   lr, {r10,ip}
    cmp     r6, r4
    blo     6f
    sub     lr, r6, r3
    ldr     ip, [lr,#4]
    cmp     r9, ip, lsl #3
    movhi   r6, lr
    bhi     4b
6:
    stmia   r6, {r7,r8}
5:
    add     r5, r5, #8
    cmp     r5, r1
    blo     3b
    cmp     r3, #8
    bne     2b
    pop     {r4-r10,pc}
.size worldSortVisible, .-worldSortVisible
.Lgaps:
    .hword 301*8,132*8,57*8,23*8,10*8,4*8,8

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
