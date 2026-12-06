/**
 * @file src/hal/arm64/mem.S
 * @brief mem module for SexyOS.
 */
        .text

        .globl  memcpy
        .type   memcpy, %function
memcpy:
        mov     x3, x0
1:      cbz     x2, 2f
        ldrb    w4, [x1], #1
        strb    w4, [x0], #1
        subs    x2, x2, #1
        b.ne    1b
2:      mov     x0, x3
        ret

        .globl  memset
        .type   memset, %function
memset:
        mov     x3, x0
1:      cbz     x2, 2f
        strb    w1, [x0], #1
        subs    x2, x2, #1
        b.ne    1b
2:      mov     x0, x3
        ret

        .globl  memmove
        .type   memmove, %function
memmove:
        mov     x3, x0
        cmp     x0, x1
        b.lo    forward
        add     x4, x1, x2
        cmp     x0, x4
        b.hs    forward

        add     x0, x0, x2
        add     x1, x1, x2
1:      cbz     x2, done
        ldrb    w4, [x1, #-1]!
        strb    w4, [x0, #-1]!
        subs    x2, x2, #1
        b.ne    1b
        b       done
forward:
1:      cbz     x2, done
        ldrb    w4, [x1], #1
        strb    w4, [x0], #1
        subs    x2, x2, #1
        b.ne    1b
done:
        mov     x0, x3
        ret

        .globl  memcmp
        .type   memcmp, %function
memcmp:
1:      cbz     x2, equal
        ldrb    w3, [x0], #1
        ldrb    w4, [x1], #1
        cmp     w3, w4
        b.ne    diff
        subs    x2, x2, #1
        b.ne    1b
equal:
        mov     w0, #0
        ret
diff:
        sub     w0, w3, w4
        ret

        .globl  strlen8
        .type   strlen8, %function
strlen8:
        mov     x1, x0
1:      ldrb    w2, [x1], #1
        cbz     w2, 2f
        b       1b
2:      sub     x0, x1, x0
        sub     x0, x0, #1
        ret

        .globl  strcmp8
        .type   strcmp8, %function
strcmp8:
1:      ldrb    w2, [x0], #1
        ldrb    w3, [x1], #1
        cmp     w2, w3
        b.ne    2f
        cbz     w2, 3f
        b       1b
2:      sub     w0, w2, w3
        ret
3:      mov     w0, #0
        ret

        .globl  strlen16
        .type   strlen16, %function
strlen16:
        mov     x1, x0
1:      ldrh    w2, [x1], #2
        cbz     w2, 2f
        b       1b
2:      sub     x0, x1, x0
        lsr     x0, x0, #1
        sub     x0, x0, #1
        ret

        .globl  strcmp16
        .type   strcmp16, %function
strcmp16:
1:      ldrh    w2, [x0], #2
        ldrh    w3, [x1], #2
        cmp     w2, w3
        b.ne    2f
        cbz     w2, 3f
        b       1b
2:      sub     w0, w2, w3
        ret
3:      mov     w0, #0
        ret

        .globl  strcpy16
        .type   strcpy16, %function
strcpy16:
        mov     x2, x0
1:      ldrh    w3, [x1], #2
        strh    w3, [x0], #2
        cbnz    w3, 1b
        mov     x0, x2
        ret

        .globl  strcat16
        .type   strcat16, %function
strcat16:
        mov     x2, x0
1:      ldrh    w3, [x0], #2
        cbnz    w3, 1b
        sub     x0, x0, #2
2:      ldrh    w3, [x1], #2
        strh    w3, [x0], #2
        cbnz    w3, 2b
        mov     x0, x2
        ret
