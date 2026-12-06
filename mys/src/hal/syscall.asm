/**
 * @file src/hal/syscall.asm
 * @brief syscall module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  linux_syscall_entry
linux_syscall_entry:
        mov     qword ptr [rip + gLinuxUserRsp], rsp
        mov     qword ptr [rip + gLinuxSysNr], rax
        mov     rsp, qword ptr [rip + gLinuxKernelRsp]

        push    qword ptr [rip + gLinuxUserSs]
        push    qword ptr [rip + gLinuxUserRsp]
        push    r11
        push    qword ptr [rip + gLinuxUserCs]
        push    rcx

        push    r15
        push    r14
        push    r13
        push    r12
        push    rbp
        push    rbx
        push    r9
        push    r8
        push    r10
        push    rdx
        push    rsi
        push    rdi
        push    rax
        mov     rax, qword ptr [rip + gLinuxSysNr]
        mov     qword ptr [rsp], rax

        mov     qword ptr [rip + gLinuxFrame], rsp
        mov     rcx, rsp
        and     rsp, -16
        sub     rsp, 32
        call    linux_syscall_dispatch
        add     rsp, 32

        mov     rsp, qword ptr [rip + gLinuxFrame]
        add     rsp, 13 * 8
        iretq

        .globl  linux_set_kernel_stack
linux_set_kernel_stack:
        mov     qword ptr [rip + gLinuxKernelRsp], rcx
        ret

        .globl  linux_enter
linux_enter:
        mov     rax, qword ptr [rsp]
        mov     qword ptr [rip + gLxRet], rax
        lea     rax, [rsp + 8]
        mov     qword ptr [rip + gLxRsp], rax
        mov     qword ptr [rip + gLxRbx], rbx
        mov     qword ptr [rip + gLxRbp], rbp
        mov     qword ptr [rip + gLxR12], r12
        mov     qword ptr [rip + gLxR13], r13
        mov     qword ptr [rip + gLxR14], r14
        mov     qword ptr [rip + gLxR15], r15

        xor     eax, eax
        mov     ax, cs
        mov     qword ptr [rip + gLinuxUserCs], rax
        xor     eax, eax
        mov     ax, ss
        mov     qword ptr [rip + gLinuxUserSs], rax

        mov     rsp, rdx
        and     rsp, -16
        sub     rsp, 8
        call    rcx

        mov     rbx, qword ptr [rip + gLxRbx]
        mov     rbp, qword ptr [rip + gLxRbp]
        mov     r12, qword ptr [rip + gLxR12]
        mov     r13, qword ptr [rip + gLxR13]
        mov     r14, qword ptr [rip + gLxR14]
        mov     r15, qword ptr [rip + gLxR15]
        mov     rsp, qword ptr [rip + gLxRsp]
        jmp     qword ptr [rip + gLxRet]

        .globl  linux_return_to_kernel
linux_return_to_kernel:
        mov     rax, rcx
        mov     rbx, qword ptr [rip + gLxRbx]
        mov     rbp, qword ptr [rip + gLxRbp]
        mov     r12, qword ptr [rip + gLxR12]
        mov     r13, qword ptr [rip + gLxR13]
        mov     r14, qword ptr [rip + gLxR14]
        mov     r15, qword ptr [rip + gLxR15]
        mov     rsp, qword ptr [rip + gLxRsp]
        jmp     qword ptr [rip + gLxRet]

        .globl  app_call
app_call:
        push    r12
        mov     r12, rsp
        mov     rax, rcx
        mov     rcx, rdx
        mov     rsp, r8
        and     rsp, -16
        sub     rsp, 32
        call    rax
        mov     rsp, r12
        pop     r12
        ret

        .bss
        .align  8
        .globl  gLinuxUserCs
        .globl  gLinuxUserSs
        .globl  gLxRet
        .globl  gLxRsp
gLinuxUserRsp:   .quad 0
gLinuxKernelRsp: .quad 0
gLinuxFrame:     .quad 0
gLinuxSysNr:     .quad 0
gLinuxUserCs:    .quad 0
gLinuxUserSs:    .quad 0
gLxRet:          .quad 0
gLxRsp:          .quad 0
gLxRbx:          .quad 0
gLxRbp:          .quad 0
gLxR12:          .quad 0
gLxR13:          .quad 0
gLxR14:          .quad 0
gLxR15:          .quad 0
