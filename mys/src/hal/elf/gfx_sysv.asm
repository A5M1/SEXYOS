/**
 * @file src/hal/elf/gfx_sysv.asm
 * @brief SysV rectangle fill primitives for ring-3 graphics
 */
.intel_syntax noprefix

        .text

        .globl  asm_fill_rect
asm_fill_rect:
        mov     r10, rsi
        mov     r11, rcx
        imul    r11, r10
        add     r11, rdx
        lea     rdi, [rdi + r11*4]
        mov     eax, dword ptr [rsp + 8]
        test    r8, r8
        jz      .Lfr_done
        test    r9, r9
        jz      .Lfr_done
        mov     rdx, r10
        sub     rdx, r8
        shl     rdx, 2
.Lfr_row:
        mov     rcx, r8
        cld
        rep stosd
        add     rdi, rdx
        dec     r9
        jnz     .Lfr_row
.Lfr_done:
        ret

        .globl  asm_clear
asm_clear:
        mov     r10, rsi
        mov     r9, rcx
        mov     eax, r8d
        test    rdx, rdx
        jz      .Lcl_done
        test    r9, r9
        jz      .Lcl_done
        mov     r11, r10
        sub     r11, rdx
        shl     r11, 2
.Lcl_row:
        mov     rcx, rdx
        cld
        rep stosd
        add     rdi, r11
        dec     r9
        jnz     .Lcl_row
.Lcl_done:
        ret
