/**
 * @file src/hal/serial.asm
 * @brief serial module for SexyOS.
 */
.intel_syntax noprefix

        .text

        .equ    COM1, 0x3f8

        .globl  serial_init
serial_init:
        push    rbx
        mov     dx, COM1 + 1
        xor     al, al
        out     dx, al
        mov     dx, COM1 + 3
        mov     al, 0x80
        out     dx, al
        mov     dx, COM1
        mov     al, 1
        out     dx, al
        mov     dx, COM1 + 1
        xor     al, al
        out     dx, al
        mov     dx, COM1 + 3
        mov     al, 3
        out     dx, al
        mov     dx, COM1 + 2
        mov     al, 0xC7
        out     dx, al
        mov     dx, COM1 + 4
        mov     al, 0x0B
        out     dx, al
        pop     rbx
        ret

        .globl  serial_putc
serial_putc:
        push    rbx
        mov     ebx, ecx
.Ltx_wait:
        mov     dx, COM1 + 5
        in      al, dx
        test    al, 0x20
        jz      .Ltx_wait
        mov     dx, COM1
        mov     al, bl
        out     dx, al
        pop     rbx
        ret

        .globl  serial_write
serial_write:
        push    rbx
        mov     rbx, rcx
.Lsw_loop:
        movzx   ecx, byte ptr [rbx]
        test    ecx, ecx
        jz      .Lsw_done
        call    serial_putc
        inc     rbx
        jmp     .Lsw_loop
.Lsw_done:
        pop     rbx
        ret

        .globl  serial_write16
serial_write16:
        push    rbx
        mov     rbx, rcx
.Lsw16_loop:
        movzx   ecx, word ptr [rbx]
        test    ecx, ecx
        jz      .Lsw16_done
        cmp     ecx, 0x7f
        jbe     .Lsw16_put
        mov     ecx, '?'
.Lsw16_put:
        call    serial_putc
        add     rbx, 2
        jmp     .Lsw16_loop
.Lsw16_done:
        pop     rbx
        ret

