/**
 * @file src/boot/bios/stage2.asm
 * @brief BIOS stage2 loader and long-mode transition
 */
.intel_syntax noprefix

.code16
.section .text
.globl _start
_start:
        cli
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        mov     ss, ax
        mov     sp, 0x7C00
        sti

        call    serial_init
        lea     si, [msg_stage2]
        call    puts

        in      al, 0x92
        or      al, 2
        out     0x92, al

        xor     ebx, ebx
        mov     dword ptr [0x5000], 0
        mov     di, 0x5010
e820_loop:
        mov     eax, 0xE820
        mov     edx, 0x534D4150
        mov     ecx, 24
        int     0x15
        jc      e820_done
        cmp     eax, 0x534D4150
        jne     e820_done
        inc     dword ptr [0x5000]
        add     di, 24
        cmp     dword ptr [0x5000], 64
        jae     e820_done
        test    ebx, ebx
        jz      e820_done
        jmp     e820_loop
e820_done:

        mov     cx, 16
kernel_load_loop:
        lea     si, [kdap]
        mov     ah, 0x42
        mov     dl, 0x80
        int     0x13
        jc      disk_error
        add     word ptr [kdap + 6], 0x400
        add     dword ptr [kdap + 8], 32
        loop    kernel_load_loop

        lea     si, [msg_kernel]
        call    puts

        mov     byte ptr [0x5FF0], 0

        mov     ax, 0x4F01
        mov     cx, 0x148
        mov     di, 0x5700
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_144
        cmp     byte ptr [0x5719], 32
        jne     vbe_144
        mov     ax, 0x4F02
        mov     bx, 0x4148
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_144
        mov     byte ptr [0x5FF0], 1
        jmp     vbe_done

vbe_144:
        mov     ax, 0x4F01
        mov     cx, 0x144
        mov     di, 0x5700
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_14c
        cmp     byte ptr [0x5719], 32
        jne     vbe_14c
        mov     ax, 0x4F02
        mov     bx, 0x4144
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_14c
        mov     byte ptr [0x5FF0], 1
        jmp     vbe_done

vbe_14c:
        mov     ax, 0x4F01
        mov     cx, 0x14C
        mov     di, 0x5700
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_118
        cmp     byte ptr [0x5719], 32
        jne     vbe_118
        mov     ax, 0x4F02
        mov     bx, 0x414C
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_118
        mov     byte ptr [0x5FF0], 1
        jmp     vbe_done

vbe_118:
        mov     ax, 0x4F01
        mov     cx, 0x118
        mov     di, 0x5700
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_115
        mov     ax, 0x4F02
        mov     bx, 0x4118
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_115
        mov     byte ptr [0x5FF0], 1
        jmp     vbe_done
vbe_115:
        mov     ax, 0x4F01
        mov     cx, 0x115
        mov     di, 0x5700
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_done
        mov     ax, 0x4F02
        mov     bx, 0x4115
        int     0x10
        cmp     ax, 0x004F
        jne     vbe_done
        mov     byte ptr [0x5FF0], 1
vbe_done:

        cli
        lgdt    [gdt_ptr]

        mov     eax, cr0
        or      eax, 1
        mov     cr0, eax

        .byte   0xEA
        .word   pm32
        .word   0x08

disk_error:
        lea     si, [msg_err]
        call    puts
        cli
        hlt
        jmp     disk_error

puts:
        lodsb
        test    al, al
        jz      1f
        call    serial_putc
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        jmp     puts
1:      ret

serial_init:
        mov     dx, 0x3F9
        xor     al, al
        out     dx, al
        mov     dx, 0x3FB
        mov     al, 0x80
        out     dx, al
        mov     dx, 0x3F8
        mov     al, 1
        out     dx, al
        mov     dx, 0x3F9
        xor     al, al
        out     dx, al
        mov     dx, 0x3FB
        mov     al, 3
        out     dx, al
        mov     dx, 0x3FA
        mov     al, 0xC7
        out     dx, al
        mov     dx, 0x3FC
        mov     al, 0x0B
        out     dx, al
        ret

serial_putc:
        push    ax
        push    bx
        push    dx
        mov     bl, al
1:      mov     dx, 0x3FD
        in      al, dx
        test    al, 0x20
        jz      1b
        mov     dx, 0x3F8
        mov     al, bl
        out     dx, al
        pop     dx
        pop     bx
        pop     ax
        ret

msg_stage2: .asciz "SexyOS stage2: loading BIOS kernel\r\n"
msg_kernel: .asciz "SexyOS stage2: entering long mode\r\n"
msg_err:    .asciz "SexyOS stage2: disk read error\r\n"

        .align  4
kdap:
        .byte   0x10, 0x00
        .word   32
        .word   0x0000
        .word   0x1000
        .quad   17

.code32
pm32:
        mov     ax, 0x10
        mov     ds, ax
        mov     es, ax
        mov     ss, ax
        mov     fs, ax
        mov     gs, ax
        mov     esp, 0x7C00

        mov     edi, 0x70000
        xor     eax, eax
        mov     ecx, 0xC00
        rep     stosd

        mov     eax, 0x71003
        mov     dword ptr [0x70000], eax
        mov     eax, 0x72003
        mov     dword ptr [0x71000], eax

        mov     edi, 0x72000
        xor     edx, edx
        mov     ecx, 32
pd_loop:
        mov     eax, edx
        or      eax, 0x83
        mov     dword ptr [edi], eax
        mov     dword ptr [edi + 4], 0
        add     edx, 0x200000
        add     edi, 8
        loop    pd_loop

        cmp     byte ptr [0x5FF0], 0
        je      lfb_done
        mov     esi, dword ptr [0x5728]
        and     esi, 0xFFE00000
        mov     eax, esi
        shr     eax, 30
        and     eax, 0x1FF
        mov     edx, 0x72000
        test    eax, eax
        jz      lfb_pd_ready
        mov     dword ptr [0x71000 + eax*8], 0x73003
        push    eax
        mov     edi, 0x73000
        xor     eax, eax
        mov     ecx, 1024
        rep     stosd
        pop     eax
        mov     edx, 0x73000
lfb_pd_ready:
        mov     eax, esi
        shr     eax, 21
        and     eax, 0x1FF
        mov     edi, eax
        mov     ecx, 4
lfb_map_loop:
        mov     eax, esi
        or      eax, 0x83
        mov     dword ptr [edx + edi*8], eax
        add     esi, 0x200000
        inc     edi
        loop    lfb_map_loop
lfb_done:

        mov     eax, cr4
        or      eax, 0x20
        mov     cr4, eax
        mov     eax, 0x70000
        mov     cr3, eax

        mov     ecx, 0xC0000080
        rdmsr
        or      eax, 0x100
        wrmsr

        mov     eax, cr0
        or      eax, 0x80000001
        mov     cr0, eax

        .byte   0xEA
        .long   0x10000
        .word   0x18

        .align  8
gdt:
        .quad   0
        .quad   0x00CF9A000000FFFF
        .quad   0x00CF92000000FFFF
        .quad   0x00AF9A000000FFFF
gdt_ptr:
        .word   gdt_ptr - gdt - 1
        .long   gdt
