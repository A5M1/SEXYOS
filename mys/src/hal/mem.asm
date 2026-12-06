/**
 * @file src/hal/mem.asm
 * @brief mem module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  memcpy
memcpy:
        push    rdi
        push    rsi
        mov     rdi, rcx
        mov     rsi, rdx
        mov     rcx, r8
        cld
        rep movsb
        mov     rax, rdi
        pop     rsi
        pop     rdi
        ret

        .globl  memset
memset:
        push    rdi
        mov     rdi, rcx
        mov     eax, edx
        mov     rcx, r8
        cld
        rep stosb
        mov     rax, rdi
        pop     rdi
        ret

        .globl  memmove
memmove:
        push    rdi
        push    rsi
        mov     rax, rcx
        cmp     rcx, rdx
        jae     .Lmm_forward
        mov     r9, rcx
        add     r9, r8
        cmp     r9, rdx
        jbe     .Lmm_forward

        mov     rdi, rcx
        add     rdi, r8
        dec     rdi
        mov     rsi, rdx
        add     rsi, r8
        dec     rsi
        mov     rcx, r8
        std
        rep movsb
        cld
        pop     rsi
        pop     rdi
        ret
.Lmm_forward:
        mov     rdi, rcx
        mov     rsi, rdx
        mov     rcx, r8
        cld
        rep movsb
        pop     rsi
        pop     rdi
        ret

        .globl  memcmp
memcmp:
        push    rdi
        push    rsi
        test    r8, r8
        jz      .Lmc_equal
        mov     r9, rcx
        mov     r10, rdx
        mov     rcx, r8
        cld
        repe cmpsb
        je      .Lmc_equal
        mov     rax, r8
        sub     rax, rcx
        dec     rax
        movzx   ecx, byte ptr [r9 + rax]
        movzx   edx, byte ptr [r10 + rax]
        mov     eax, 1
        cmp     ecx, edx
        ja      .Lmc_done
        mov     eax, -1
.Lmc_done:
        pop     rsi
        pop     rdi
        ret
.Lmc_equal:
        xor     eax, eax
        pop     rsi
        pop     rdi
        ret

        .globl  strlen16
strlen16:
        mov     rax, rcx
.Lsl16_loop:
        cmp     word ptr [rax], 0
        je      .Lsl16_done
        add     rax, 2
        jmp     .Lsl16_loop
.Lsl16_done:
        sub     rax, rcx
        shr     rax, 1
        ret

        .globl  strcmp16
strcmp16:
        xor     eax, eax
.Lsc16_loop:
        movzx   r8d, word ptr [rcx]
        movzx   r9d, word ptr [rdx]
        sub     r8d, r9d
        jne     .Lsc16_done
        test    r9d, r9d
        jz      .Lsc16_done
        add     rcx, 2
        add     rdx, 2
        jmp     .Lsc16_loop
.Lsc16_done:
        mov     eax, r8d
        ret

        .globl  strcpy16
strcpy16:
        mov     rax, rcx
.Lcpy16_loop:
        mov     r8w, word ptr [rdx]
        mov     word ptr [rcx], r8w
        test    r8w, r8w
        jz      .Lcpy16_done
        add     rcx, 2
        add     rdx, 2
        jmp     .Lcpy16_loop
.Lcpy16_done:
        ret

        .globl  strcat16
strcat16:
        mov     rax, rcx
.Lcat16_seek:
        cmp     word ptr [rcx], 0
        je      .Lcat16_copy
        add     rcx, 2
        jmp     .Lcat16_seek
.Lcat16_copy:
        mov     r8w, word ptr [rdx]
        mov     word ptr [rcx], r8w
        test    r8w, r8w
        jz      .Lcat16_done
        add     rcx, 2
        add     rdx, 2
        jmp     .Lcat16_copy
.Lcat16_done:
        ret

        .globl  strlen8
strlen8:
        mov     rax, rcx
.Lsl8_loop:
        cmp     byte ptr [rax], 0
        je      .Lsl8_done
        inc     rax
        jmp     .Lsl8_loop
.Lsl8_done:
        sub     rax, rcx
        ret

        .globl  strcmp8
strcmp8:
        xor     eax, eax
.Lsc8_loop:
        movzx   r8d, byte ptr [rcx]
        movzx   r9d, byte ptr [rdx]
        sub     r8d, r9d
        jne     .Lsc8_done
        test    r9d, r9d
        jz      .Lsc8_done
        inc     rcx
        inc     rdx
        jmp     .Lsc8_loop
.Lsc8_done:
        mov     eax, r8d
        ret

