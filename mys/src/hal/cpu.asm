/**
 * @file src/hal/cpu.asm
 * @brief cpu module for SexyOS.
 */
.intel_syntax noprefix
        .text

        .globl  cpu_cpuid
cpu_cpuid:
        push    rbx
        mov     eax, ecx
        mov     ecx, edx
        cpuid
        mov     dword ptr [r8], eax
        mov     dword ptr [r9], ebx
        mov     r10, qword ptr [rsp + 40]
        mov     dword ptr [r10], ecx
        mov     r10, qword ptr [rsp + 48]
        mov     dword ptr [r10], edx
        pop     rbx
        ret

        .globl  cpu_rdtsc
cpu_rdtsc:
        rdtsc
        shl     rdx, 32
        or      rax, rdx
        ret

        .globl  cpu_rdtscp
cpu_rdtscp:
        rdtscp
        shl     rdx, 32
        or      rax, rdx
        ret

        .globl  cpu_read_cs
cpu_read_cs:
        xor     eax, eax
        mov     ax, cs
        ret

        .globl  cpu_read_cr0
cpu_read_cr0:
        mov     rax, cr0
        ret

        .globl  cpu_read_cr2
cpu_read_cr2:
        mov     rax, cr2
        ret

        .globl  cpu_read_cr3
cpu_read_cr3:
        mov     rax, cr3
        ret

        .globl  cpu_write_cr3
cpu_write_cr3:
        mov     cr3, rcx
        ret

        .globl  cpu_read_cr4
cpu_read_cr4:
        mov     rax, cr4
        ret

        .globl  cpu_read_msr
cpu_read_msr:
        mov     ecx, ecx
        rdmsr
        shl     rdx, 32
        or      rax, rdx
        ret

        .globl  cpu_write_msr
cpu_write_msr:
        mov     ecx, ecx
        mov     rax, rdx
        mov     r8, rdx
        shr     r8, 32
        mov     rdx, r8
        wrmsr
        ret

        .globl  cpu_sidt
cpu_sidt:
        sidt    [rcx]
        ret

        .globl  cpu_lidt
cpu_lidt:
        lidt    [rcx]
        ret

        .globl  cpu_sgdt
cpu_sgdt:
        sgdt    [rcx]
        ret

        .globl  cpu_lgdt
cpu_lgdt:
        lgdt    [rcx]
        ret

        .globl  cpu_ltr
cpu_ltr:
        ltr     cx
        ret

        .globl  cpu_read_ss
cpu_read_ss:
        xor     eax, eax
        mov     ax, ss
        ret

        .globl  cpu_read_ds
cpu_read_ds:
        xor     eax, eax
        mov     ax, ds
        ret

        .globl  cpu_load_gdt
cpu_load_gdt:
        lgdt    [rcx]
        movzx   eax, r8w
        mov     ds, ax
        mov     es, ax
        mov     fs, ax
        mov     gs, ax
        mov     ss, ax
        movzx   rdx, dx
        push    rdx
        lea     rax, [rip + .Lgdt_reload]
        push    rax
        retfq
.Lgdt_reload:
        ret

        .globl  cpu_invlpg
cpu_invlpg:
        invlpg  [rcx]
        ret

        .globl  cpu_hlt
cpu_hlt:
        hlt
        ret

        .globl  cpu_cli
cpu_cli:
        cli
        ret

        .globl  cpu_sti
cpu_sti:
        sti
        ret

        .globl  cpu_idle
cpu_idle:
        push    rdi
        push    rsi
        sub     rsp, 8
        call    kernel_yield
        add     rsp, 8
        pop     rsi
        pop     rdi
        ret

        .globl  cpu_read_rflags
cpu_read_rflags:
        pushfq
        pop     rax
        ret

        .globl  cpu_inb
cpu_inb:
        mov     dx, cx
        in      al, dx
        movzx   eax, al
        ret

        .globl  cpu_outb
cpu_outb:
        mov     al, dl
        mov     dx, cx
        out     dx, al
        ret

        .globl  cpu_inw
cpu_inw:
        mov     dx, cx
        in      ax, dx
        movzx   eax, ax
        ret

        .globl  cpu_inl
cpu_inl:
        mov     dx, cx
        in      eax, dx
        ret

        .globl  cpu_outw
cpu_outw:
        mov     ax, dx
        mov     dx, cx
        out     dx, ax
        ret

        .globl  cpu_outl
cpu_outl:
        mov     eax, edx
        mov     dx, cx
        out     dx, eax
        ret

        .globl  cpu_io_wait
cpu_io_wait:
        mov     al, 0
        mov     dx, 0x80
        out     dx, al
        ret

        .globl  cpu_read_pmc
cpu_read_pmc:
        mov     ecx, ecx
        rdpmc
        shl     rdx, 32
        or      rax, rdx
        ret

        .globl  cpu_cr3_phys
cpu_cr3_phys:
        mov     rax, cr3
        and     rax, -4096
        ret

