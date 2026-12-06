/**
 * @file src/boot/bios/bios_kernel_entry.asm
 * @brief 64-bit BIOS kernel entry and serial output
 */
.intel_syntax noprefix

        .text
        .globl  _start64
_start64:
        mov     rsp, 0x80000
        xor     rbp, rbp

        mov     rax, cr0
        and     rax, -13
        mov     cr0, rax
        mov     rax, cr4
        or      rax, 0x600
        mov     cr4, rax

        call    bios_kernel_main
        cli
        hlt
        jmp     _start64

        .globl  bios_serial_putc
bios_serial_putc:

        mov     dx, 0x3FD
1:      in      al, dx
        test    al, 0x20
        jz      1b
        mov     dx, 0x3F8
        mov     al, dil
        out     dx, al
        ret

        .globl  bios_serial_write
bios_serial_write:

        push    rbx
        mov     rbx, rdi
1:      movzx   edi, byte ptr [rbx]
        test    dil, dil
        jz      2f
        call    bios_serial_putc
        inc     rbx
        jmp     1b
2:      pop     rbx
        ret

        .globl  bios_inb
bios_inb:
        mov     dx, di
        in      al, dx
        movzx   eax, al
        ret

        .globl  bios_outb
bios_outb:
        mov     dx, di
        mov     al, sil
        out     dx, al
        ret

        .globl  bios_inw
bios_inw:
        mov     dx, di
        in      ax, dx
        movzx   eax, ax
        ret

        .globl  bios_outw
bios_outw:
        mov     dx, di
        mov     ax, si
        out     dx, ax
        ret

        .globl  bios_halt
bios_halt:
        cli
        hlt
        jmp     bios_halt
