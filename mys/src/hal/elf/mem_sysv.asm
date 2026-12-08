/**
 * @file src/hal/elf/mem_sysv.asm
 * @brief SysV memory and string primitives for ring-3 code
 */
.intel_syntax noprefix

        .text

        .globl  memcpy
memcpy:
        mov     rax, rdi
        mov     rcx, rdx
        cld
        rep movsb
        ret

        .globl  memset
memset:
        mov     r8, rdi
        mov     rcx, rdx
        mov     eax, esi
        cld
        rep stosb
        mov     rax, r8
        ret

        .globl  memmove
memmove:
        mov     rax, rdi
        mov     rcx, rdx
        test    rcx, rcx
        jz      .Lmm_done
        cmp     rdi, rsi
        jbe     .Lmm_forward
        mov     r8, rdi
        add     r8, rcx
        cmp     r8, rsi
        jbe     .Lmm_forward
        lea     rdi, [rdi + rcx - 1]
        lea     rsi, [rsi + rcx - 1]
        std
        rep movsb
        cld
        ret
.Lmm_forward:
        cld
        rep movsb
.Lmm_done:
        ret

        .globl  memcmp
memcmp:
        xor     eax, eax
        test    rdx, rdx
        jz      .Lmc_done
.Lmc_loop:
        movzx   ecx, byte ptr [rdi]
        movzx   r8d, byte ptr [rsi]
        cmp     ecx, r8d
        jne     .Lmc_diff
        inc     rdi
        inc     rsi
        dec     rdx
        jnz     .Lmc_loop
        ret
.Lmc_diff:
        mov     eax, ecx
        sub     eax, r8d
.Lmc_done:
        ret

        .globl  strlen16
strlen16:
        mov     rax, rdi
.Lsl16_loop:
        cmp     word ptr [rax], 0
        je      .Lsl16_done
        add     rax, 2
        jmp     .Lsl16_loop
.Lsl16_done:
        sub     rax, rdi
        shr     rax, 1
        ret

        .globl  strcmp16
strcmp16:
        xor     eax, eax
.Lsc16_loop:
        movzx   ecx, word ptr [rdi]
        movzx   r8d, word ptr [rsi]
        sub     ecx, r8d
        jne     .Lsc16_done
        test    r8d, r8d
        jz      .Lsc16_done
        add     rdi, 2
        add     rsi, 2
        jmp     .Lsc16_loop
.Lsc16_done:
        mov     eax, ecx
        ret

        .globl  strcpy16
strcpy16:
        mov     rax, rdi
.Lcpy16_loop:
        mov     cx, word ptr [rsi]
        mov     word ptr [rdi], cx
        test    cx, cx
        jz      .Lcpy16_done
        add     rdi, 2
        add     rsi, 2
        jmp     .Lcpy16_loop
.Lcpy16_done:
        ret

        .globl  strcat16
strcat16:
        mov     rax, rdi
.Lcat16_seek:
        cmp     word ptr [rdi], 0
        je      .Lcat16_copy
        add     rdi, 2
        jmp     .Lcat16_seek
.Lcat16_copy:
        mov     cx, word ptr [rsi]
        mov     word ptr [rdi], cx
        test    cx, cx
        jz      .Lcat16_done
        add     rdi, 2
        add     rsi, 2
        jmp     .Lcat16_copy
.Lcat16_done:
        ret

        .globl  strlen8
strlen8:
        mov     rax, rdi
.Lsl8_loop:
        cmp     byte ptr [rax], 0
        je      .Lsl8_done
        inc     rax
        jmp     .Lsl8_loop
.Lsl8_done:
        sub     rax, rdi
        ret

        .globl  strcmp8
strcmp8:
        xor     eax, eax
.Lsc8_loop:
        movzx   ecx, byte ptr [rdi]
        movzx   r8d, byte ptr [rsi]
        sub     ecx, r8d
        jne     .Lsc8_done
        test    r8d, r8d
        jz      .Lsc8_done
        inc     rdi
        inc     rsi
        jmp     .Lsc8_loop
.Lsc8_done:
        mov     eax, ecx
        ret

        .globl  strlen
strlen:
        mov     rax, rdi
.Lstrlen_loop:
        cmp     byte ptr [rax], 0
        je      .Lstrlen_done
        inc     rax
        jmp     .Lstrlen_loop
.Lstrlen_done:
        sub     rax, rdi
        ret

        .globl  strnlen
strnlen:
        mov     rax, rdi
        mov     rcx, rsi
.Lstrnlen_loop:
        test    rcx, rcx
        jz      .Lstrnlen_done
        cmp     byte ptr [rax], 0
        je      .Lstrnlen_done
        inc     rax
        dec     rcx
        jmp     .Lstrnlen_loop
.Lstrnlen_done:
        sub     rax, rdi
        ret

        .globl  strcmp
strcmp:
        xor     eax, eax
.Lstrcmp_loop:
        movzx   ecx, byte ptr [rdi]
        movzx   r8d, byte ptr [rsi]
        sub     ecx, r8d
        jne     .Lstrcmp_done
        test    r8d, r8d
        jz      .Lstrcmp_done
        inc     rdi
        inc     rsi
        jmp     .Lstrcmp_loop
.Lstrcmp_done:
        mov     eax, ecx
        ret

        .globl  strncmp
strncmp:
        xor     eax, eax
        xor     ecx, ecx
.Lstrncmp_loop:
        test    rdx, rdx
        jz      .Lstrncmp_done
        movzx   ecx, byte ptr [rdi]
        movzx   r8d, byte ptr [rsi]
        sub     ecx, r8d
        jne     .Lstrncmp_done
        test    r8d, r8d
        jz      .Lstrncmp_done
        inc     rdi
        inc     rsi
        dec     rdx
        jmp     .Lstrncmp_loop
.Lstrncmp_done:
        mov     eax, ecx
        ret

        .globl  strcpy
strcpy:
        mov     rax, rdi
.Lstrcpy_loop:
        mov     cl, byte ptr [rsi]
        mov     byte ptr [rdi], cl
        test    cl, cl
        jz      .Lstrcpy_done
        inc     rdi
        inc     rsi
        jmp     .Lstrcpy_loop
.Lstrcpy_done:
        ret

        .globl  strncpy
strncpy:
        mov     rax, rdi
.Lstrncpy_copy:
        test    rdx, rdx
        jz      .Lstrncpy_done
        mov     cl, byte ptr [rsi]
        test    cl, cl
        jz      .Lstrncpy_pad
        mov     byte ptr [rdi], cl
        inc     rdi
        inc     rsi
        dec     rdx
        jmp     .Lstrncpy_copy
.Lstrncpy_pad:
        mov     byte ptr [rdi], 0
        inc     rdi
        dec     rdx
        jmp     .Lstrncpy_copy
.Lstrncpy_done:
        ret

        .globl  strcat
strcat:
        mov     rax, rdi
.Lstrcat_seek:
        cmp     byte ptr [rdi], 0
        je      .Lstrcat_copy
        inc     rdi
        jmp     .Lstrcat_seek
.Lstrcat_copy:
        mov     cl, byte ptr [rsi]
        mov     byte ptr [rdi], cl
        test    cl, cl
        jz      .Lstrcat_done
        inc     rdi
        inc     rsi
        jmp     .Lstrcat_copy
.Lstrcat_done:
        ret

        .globl  strncat
strncat:
        mov     rax, rdi
.Lstrncat_seek:
        cmp     byte ptr [rdi], 0
        je      .Lstrncat_copy
        inc     rdi
        jmp     .Lstrncat_seek
.Lstrncat_copy:
        test    rdx, rdx
        jz      .Lstrncat_done
        mov     cl, byte ptr [rsi]
        test    cl, cl
        jz      .Lstrncat_done
        mov     byte ptr [rdi], cl
        inc     rdi
        inc     rsi
        dec     rdx
        jmp     .Lstrncat_copy
.Lstrncat_done:
        mov     byte ptr [rdi], 0
        ret

        .globl  strchr
strchr:
        mov     dl, sil
.Lstrchr_loop:
        mov     al, byte ptr [rdi]
        cmp     al, dl
        je      .Lstrchr_found
        test    al, al
        jz      .Lstrchr_none
        inc     rdi
        jmp     .Lstrchr_loop
.Lstrchr_found:
        mov     rax, rdi
        ret
.Lstrchr_none:
        xor     eax, eax
        ret

        .globl  strrchr
strrchr:
        mov     dl, sil
        xor     r8d, r8d
.Lstrrchr_loop:
        mov     al, byte ptr [rdi]
        cmp     al, dl
        jne     .Lstrrchr_next
        mov     r8, rdi
.Lstrrchr_next:
        test    al, al
        jz      .Lstrrchr_done
        inc     rdi
        jmp     .Lstrrchr_loop
.Lstrrchr_done:
        mov     rax, r8
        ret
