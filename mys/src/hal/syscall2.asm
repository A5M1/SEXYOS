/**
 * @file src/hal/syscall2.asm
 * @brief syscall2 module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  int80_entry
int80_entry:
        push    rbx
        push    rbp
        push    rdi
        push    rsi
        push    rdx
        push    r8
        push    r9
        push    r10
        sub     rsp, 64
        mov     qword ptr [rsp + 0],  rax
        mov     qword ptr [rsp + 8],  rdi
        mov     qword ptr [rsp + 16], rsi
        mov     qword ptr [rsp + 24], rdx
        mov     qword ptr [rsp + 32], r10
        mov     qword ptr [rsp + 40], r8
        mov     qword ptr [rsp + 48], r9

        mov     rax, qword ptr [rsp + 136]
        mov     qword ptr [rsp + 56], rax
        mov     rbp, rsp
        mov     rcx, rbp
        and     rsp, -16
        sub     rsp, 32
        call    sys_dispatch
        mov     rsp, rbp
        add     rsp, 64
        pop     r10
        pop     r9
        pop     r8
        pop     rdx
        pop     rsi
        pop     rdi
        pop     rbp
        pop     rbx
        iretq

        .globl  syscall_invoke
syscall_invoke:
        push    rbx
        mov     rax, rcx
        mov     rdi, rdx
        mov     rsi, r8
        mov     rdx, r9
        int     0x80
        pop     rbx
        ret
