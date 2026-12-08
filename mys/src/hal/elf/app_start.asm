/**
 * @file src/hal/app_start.asm
 * @brief app_start module for SexyOS.
 */
.intel_syntax noprefix

        .text
        .globl  _start
_start:
        cld
        mov     rdi, rcx
        sub     rsp, 40
        call    main
        add     rsp, 40
        mov     edi, eax
        mov     eax, 60
        int     0x80
        ret

        .data
        .globl  __sexyos_app
__sexyos_app:
        .quad   0x534558594F53

