/**
 * @file src/hal/usyscall.asm
 * @brief usyscall module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  __usys3
__usys3:
        mov     rax, rdi
        mov     rdi, rsi
        mov     rsi, rdx
        mov     rdx, rcx
        int     0x80
        ret

        .globl  __usys0
__usys0:
        mov     rax, rdi
        xor     edi, edi
        xor     esi, esi
        xor     edx, edx
        int     0x80
        ret

        .globl  __usys6
__usys6:
        mov     rax, rdi
        mov     rdi, rsi
        mov     rsi, rdx
        mov     rdx, rcx
        mov     r10, r8
        mov     r8, r9
        mov     r9, [rsp + 8]
        int     0x80
        ret
