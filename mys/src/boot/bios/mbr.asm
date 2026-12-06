/**
 * @file src/boot/bios/mbr.asm
 * @brief legacy BIOS master boot record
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
        mov     byte ptr [drive], dl

        call    serial_init
        lea     si, [msg_boot]
        call    puts

        xor     ah, ah
        mov     dl, byte ptr [drive]
        int     0x13
        jc      disk_error

        lea     si, [dap]
        mov     ah, 0x42
        mov     dl, byte ptr [drive]
        int     0x13
        jc      disk_error

        lea     si, [msg_ok]
        call    puts
        mov     ax, 0x8000
        jmp     ax

disk_error:
        lea     si, [msg_err]
        call    puts
        cli
        hlt
        jmp     disk_error

puts:
        lodsb
        test    al, al
        jz      puts_done
        call    serial_putc
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        jmp     puts
puts_done:
        ret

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

msg_boot:       .asciz "SexyOS MBR: loading stage2\r\n"
msg_ok:         .asciz "SexyOS MBR: jumping to stage2\r\n"
msg_err:        .asciz "SexyOS MBR: disk read error\r\n"

        .align  4
dap:
        .byte   0x10, 0x00
        .word   16
        .word   0x8000
        .word   0x0000
        .quad   1

drive:  .byte   0

        .space  446 - (. - _start), 0
        .byte   0x80
        .byte   0, 0, 0
        .byte   0x06
        .byte   0, 0, 0
        .long   2048
        .long   32768
        .space  48, 0
        .word   0xAA55
