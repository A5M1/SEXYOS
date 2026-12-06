/**
 * @file src/hal/elf/port_sysv.asm
 * @brief SysV port I/O primitives for ring-3 drivers
 */
.intel_syntax noprefix

        .text

        .globl  cpu_inb
cpu_inb:
        mov     dx, di
        in      al, dx
        movzx   eax, al
        ret

        .globl  cpu_outb
cpu_outb:
        mov     dx, di
        mov     al, sil
        out     dx, al
        ret

        .globl  cpu_inw
cpu_inw:
        mov     dx, di
        in      ax, dx
        movzx   eax, ax
        ret

        .globl  cpu_outw
cpu_outw:
        mov     dx, di
        mov     ax, si
        out     dx, ax
        ret

        .globl  cpu_inl
cpu_inl:
        mov     dx, di
        in      eax, dx
        ret

        .globl  cpu_outl
cpu_outl:
        mov     dx, di
        mov     eax, esi
        out     dx, eax
        ret

        .globl  cpu_io_wait
cpu_io_wait:
        xor     eax, eax
        out     0x80, al
        ret
