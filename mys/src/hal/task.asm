/**
 * @file src/hal/task.asm
 * @brief task module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  task_switch
task_switch:
        push    rbx
        push    rbp
        push    rdi
        push    rsi
        push    r12
        push    r13
        push    r14
        push    r15
        mov     qword ptr [rcx], rsp
        mov     rsp, rdx
        pop     r15
        pop     r14
        pop     r13
        pop     r12
        pop     rsi
        pop     rdi
        pop     rbp
        pop     rbx
        ret

        .globl  task_entry_trampoline
task_entry_trampoline:
        and     rsp, -16
        sub     rsp, 32
        mov     rcx, r13
        mov     rdi, r13
        call    r12
        call    task_exit
.Ltask_halt:
        hlt
        jmp     .Ltask_halt
