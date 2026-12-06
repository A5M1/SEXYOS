/**
 * @file src/hal/efi_entry.asm
 * @brief efi_entry module for SexyOS.
 */
.intel_syntax noprefix

        .text
        .globl  efi_entry
efi_entry:
        cld
        jmp     efi_main
1:      hlt
        jmp     1b
