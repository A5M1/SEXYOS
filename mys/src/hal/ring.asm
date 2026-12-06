/**
 * @file src/hal/ring.asm
 * @brief ring module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  ring3_enter
ring3_enter:
        mov     rax, qword ptr [rsp]
        mov     qword ptr [rip + gRing3Ret], rax
        lea     rax, [rsp + 8]
        mov     qword ptr [rip + gRing3Rsp], rax
        mov     qword ptr [rip + gRing3Rbx], rbx
        mov     qword ptr [rip + gRing3Rbp], rbp
        mov     qword ptr [rip + gRing3R12], r12
        mov     qword ptr [rip + gRing3R13], r13
        mov     qword ptr [rip + gRing3R14], r14
        mov     qword ptr [rip + gRing3R15], r15
        mov     qword ptr [rip + gRing3Rdi], rdi
        mov     qword ptr [rip + gRing3Rsi], rsi

        mov     r9, rcx
        mov     r10, rdx
        mov     rcx, r8

        movzx   eax, word ptr [rip + gGdtUserDs]
        push    rax
        push    r10
        push    qword ptr [rip + gRing3Rflags]
        movzx   eax, word ptr [rip + gGdtUserCs]
        push    rax
        push    r9
        iretq

        .globl  ring3_leave
ring3_leave:
        mov     rax, rcx
        mov     rbx, qword ptr [rip + gRing3Rbx]
        mov     rbp, qword ptr [rip + gRing3Rbp]
        mov     r12, qword ptr [rip + gRing3R12]
        mov     r13, qword ptr [rip + gRing3R13]
        mov     r14, qword ptr [rip + gRing3R14]
        mov     r15, qword ptr [rip + gRing3R15]
        mov     rdi, qword ptr [rip + gRing3Rdi]
        mov     rsi, qword ptr [rip + gRing3Rsi]
        mov     rsp, qword ptr [rip + gRing3Rsp]
        jmp     qword ptr [rip + gRing3Ret]

        .section .data
        .globl  ring3_test_start
        .globl  ring3_test_end
ring3_test_start:
        mov     eax, 1
        mov     edi, 1
        lea     rsi, [rip + ring3_msg]
        mov     edx, 23
        int     0x80
        mov     eax, 60
        xor     edi, edi
        int     0x80
ring3_msg:
        .ascii  "ring3: hello from CPL3\n"
ring3_msg_end:
ring3_test_end:
gRing3Rflags:   .quad 0x2

        .section .bss
        .align  8
gRing3Ret:      .quad 0
gRing3Rsp:      .quad 0
gRing3Rbx:      .quad 0
gRing3Rbp:      .quad 0
gRing3R12:      .quad 0
gRing3R13:      .quad 0
gRing3R14:      .quad 0
gRing3R15:      .quad 0
gRing3Rdi:      .quad 0
gRing3Rsi:      .quad 0
