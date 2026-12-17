/**
 * @file src/hal/interrupts.asm
 * @brief interrupts module for SexyOS.
 */
.intel_syntax noprefix

        .text

.macro ISR_NOERR n
        .globl  isr_stub_\n
isr_stub_\n:
        push   0
        push   \n
        jmp     isr_common
.endm

.macro ISR_ERR n
        .globl  isr_stub_\n
isr_stub_\n:
        push   \n
        jmp     isr_common
.endm

        ISR_NOERR 0
        ISR_NOERR 1
        ISR_NOERR 2
        ISR_NOERR 3
        ISR_NOERR 4
        ISR_NOERR 5
        ISR_NOERR 6
        ISR_NOERR 7
        ISR_ERR   8
        ISR_NOERR 9
        ISR_ERR   10
        ISR_ERR   11
        ISR_ERR   12
        ISR_ERR   13
        ISR_ERR   14
        ISR_NOERR 15
        ISR_NOERR 16
        ISR_ERR   17
        ISR_NOERR 18
        ISR_NOERR 19
        ISR_NOERR 20
        ISR_ERR   21
        ISR_NOERR 22
        ISR_NOERR 23
        ISR_NOERR 24
        ISR_NOERR 25
        ISR_NOERR 26
        ISR_NOERR 27
        ISR_NOERR 28
        ISR_ERR   29
        ISR_ERR   30
        ISR_NOERR 31
        ISR_NOERR 33

isr_common:
        push    rax
        push    rcx
        push    rdx
        push    rbx
        push    rbp
        push    rsi
        push    rdi
        push    r8
        push    r9
        push    r10
        push    r11
        push    r12
        push    r13
        push    r14
        push    r15

        mov     rbp, rsp
        mov     rcx, rsp
        and     rsp, -16
        sub     rsp, 32
        call    interrupt_dispatch
        mov     rsp, rbp

        pop     r15
        pop     r14
        pop     r13
        pop     r12
        pop     r11
        pop     r10
        pop     r9
        pop     r8
        pop     rdi
        pop     rsi
        pop     rbp
        pop     rbx
        pop     rdx
        pop     rcx
        pop     rax

        add     rsp, 16
        iretq

        .data
        .align  8
        .globl  isr_stub_table
isr_stub_table:
        .quad   isr_stub_0
        .quad   isr_stub_1
        .quad   isr_stub_2
        .quad   isr_stub_3
        .quad   isr_stub_4
        .quad   isr_stub_5
        .quad   isr_stub_6
        .quad   isr_stub_7
        .quad   isr_stub_8
        .quad   isr_stub_9
        .quad   isr_stub_10
        .quad   isr_stub_11
        .quad   isr_stub_12
        .quad   isr_stub_13
        .quad   isr_stub_14
        .quad   isr_stub_15
        .quad   isr_stub_16
        .quad   isr_stub_17
        .quad   isr_stub_18
        .quad   isr_stub_19
        .quad   isr_stub_20
        .quad   isr_stub_21
        .quad   isr_stub_22
        .quad   isr_stub_23
        .quad   isr_stub_24
        .quad   isr_stub_25
        .quad   isr_stub_26
        .quad   isr_stub_27
        .quad   isr_stub_28
        .quad   isr_stub_29
        .quad   isr_stub_30
        .quad   isr_stub_31
        .globl  isr_stub_table_end
isr_stub_table_end:
