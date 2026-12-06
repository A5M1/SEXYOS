/**
 * @file src/hal/gfx.asm
 * @brief gfx module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .globl  asm_fill_rect
asm_fill_rect:
        mov     r10, qword ptr [rsp + 40]
        mov     r11, qword ptr [rsp + 48]
        mov     eax, dword ptr [rsp + 56]
        test    r10, r10
        jz      .Lfr_done
        test    r11, r11
        jz      .Lfr_done

        push    rdi
        push    rsi
        imul    rdx, rdx, 4
        imul    r9, rdx
        lea     r9, [r9 + r8*4]
        lea     rdi, [rcx + r9]
        mov     rsi, rdx
        mov     r8, r10
        mov     rdx, rsi
        shl     r8, 2
        sub     rdx, r8
        shr     r8, 2
.Lfr_row:
        mov     rcx, r8
        rep stosd
        add     rdi, rdx
        dec     r11
        jnz     .Lfr_row
        pop     rsi
        pop     rdi
.Lfr_done:
        ret

        .globl  asm_clear
asm_clear:
        mov     eax, dword ptr [rsp + 40]
        test    r8, r8
        jz      .Lcl_done
        test    r9, r9
        jz      .Lcl_done
        push    rdi
        shl     rdx, 2
        mov     r10, r8
        shl     r10, 2
        sub     rdx, r10
        mov     rdi, rcx
.Lcl_row:
        mov     rcx, r8
        rep stosd
        add     rdi, rdx
        dec     r9
        jnz     .Lcl_row
        pop     rdi
.Lcl_done:
        ret

        .globl  asm_draw_hline
asm_draw_hline:
        mov     r10, qword ptr [rsp + 40]
        mov     eax, dword ptr [rsp + 48]
        test    r10, r10
        jz      .Lhl_done
        push    rdi
        imul    rdx, rdx, 4
        imul    r9, rdx
        lea     r9, [r9 + r8*4]
        lea     rdi, [rcx + r9]
        mov     rcx, r10
        rep stosd
        pop     rdi
.Lhl_done:
        ret

        .globl  asm_copy_rect
asm_copy_rect:
        push    rdi
        push    rbx
        push    rsi
        mov     r10, qword ptr [rsp + 64]
        mov     r11, qword ptr [rsp + 72]
        mov     rax, qword ptr [rsp + 80]
        mov     rbx, qword ptr [rsp + 88]
        mov     rsi, r9
        test    rax, rax
        jz      .Lcr_done
        test    rbx, rbx
        jz      .Lcr_done

        shl     rdx, 2
        imul    r9, rdx
        lea     r9, [r9 + r8*4]
        lea     rdi, [rcx + r9]

        shl     r11, 2
        imul    rsi, r11
        lea     r10, [r10 + rsi]
        lea     r10, [r10 + r8*4]

.Lcr_row:
        mov     r9, rdi
        mov     rsi, r10
        mov     rcx, rax
        rep movsd
        add     r9, rdx
        add     r10, r11
        mov     rdi, r9
        dec     rbx
        jnz     .Lcr_row
.Lcr_done:
        pop     rsi
        pop     rbx
        pop     rdi
        ret

