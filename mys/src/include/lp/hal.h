/**
 * @file src/include/lp/hal.h
 * @brief hal module for SexyOS.
 */
#ifndef LP_HAL_H
#define LP_HAL_H

#include "lp/types.h"

LP_API void  *memcpy(void *dst, const void *src, UINTN n);
LP_API void  *memset(void *dst, int c, UINTN n);
LP_API void  *memmove(void *dst, const void *src, UINTN n);
LP_API int    memcmp(const void *a, const void *b, UINTN n);
LP_API UINTN  strlen16(const CHAR16 *s);
LP_API int    strcmp16(const CHAR16 *a, const CHAR16 *b);
LP_API CHAR16 *strcpy16(CHAR16 *dst, const CHAR16 *src);
LP_API CHAR16 *strcat16(CHAR16 *dst, const CHAR16 *src);
LP_API UINTN  strlen8(const char *s);
LP_API int    strcmp8(const char *a, const char *b);

KAPI_API void   cpu_cpuid(UINT32 leaf, UINT32 subleaf,
                          UINT32 *a, UINT32 *b, UINT32 *c, UINT32 *d);
KAPI_API UINT64 cpu_rdtsc(void);
KAPI_API UINT64 cpu_rdtscp(void);
KAPI_API UINT16 cpu_read_cs(void);
KAPI_API UINT64 cpu_read_cr0(void);
KAPI_API UINT64 cpu_read_cr2(void);
KAPI_API UINT64 cpu_read_cr3(void);
KAPI_API void   cpu_write_cr3(UINT64 cr3);
KAPI_API UINT64 cpu_read_cr4(void);
KAPI_API UINT64 cpu_read_msr(UINT32 msr);
KAPI_API void   cpu_write_msr(UINT32 msr, UINT64 value);
KAPI_API void   cpu_sidt(void *idtr);
KAPI_API void   cpu_lidt(const void *idtr);
KAPI_API void   cpu_sgdt(void *gdtr);
KAPI_API void   cpu_lgdt(void *gdtr);
KAPI_API void   cpu_ltr(UINT16 selector);
KAPI_API UINT16 cpu_read_ss(void);
KAPI_API UINT16 cpu_read_ds(void);
KAPI_API void   cpu_load_gdt(void *gdtr, UINT16 code_sel, UINT16 data_sel);
KAPI_API void   cpu_invlpg(void *addr);
KAPI_API void   cpu_hlt(void);
KAPI_API void   cpu_cli(void);
KAPI_API void   cpu_sti(void);
KAPI_API void   cpu_idle(void);
LP_API void     lp_yield(void);
KAPI_API UINT64 cpu_read_rflags(void);
LP_API UINT8    cpu_inb(UINT16 port);
LP_API void     cpu_outb(UINT16 port, UINT8 value);
LP_API UINT16   cpu_inw(UINT16 port);
LP_API void     cpu_outw(UINT16 port, UINT16 value);
LP_API UINT32   cpu_inl(UINT16 port);
LP_API void     cpu_outl(UINT16 port, UINT32 value);
LP_API void     cpu_io_wait(void);
KAPI_API UINT64 cpu_read_pmc(UINT32 counter);
KAPI_API UINT64 cpu_cr3_phys(void);

KAPI_API void serial_init(void);
KAPI_API void serial_putc(int c);
KAPI_API void serial_write(const char *s);
KAPI_API void serial_write16(const CHAR16 *s);

LP_API void asm_fill_rect(UINT32 *fb, UINTN stride, UINTN x, UINTN y,
                          UINTN w, UINTN h, UINT32 color);
LP_API void asm_clear(UINT32 *fb, UINTN stride, UINTN width, UINTN height,
                      UINT32 color);
LP_API void asm_draw_hline(UINT32 *fb, UINTN stride, UINTN x, UINTN y,
                           UINTN w, UINT32 color);
LP_API void asm_copy_rect(UINT32 *dst, UINTN dst_stride, UINTN dst_x, UINTN dst_y,
                          const UINT32 *src, UINTN src_stride, UINTN w, UINTN h);

extern UINT64 isr_stub_table[];

struct InterruptFrame;
KAPI_API void intr_init(void);
KAPI_API void intr_test_break(void);
KAPI_API void interrupt_dispatch(struct InterruptFrame *frame);
KAPI_API void intr_set_user_fault_handler(void (LP_API *fn)(struct InterruptFrame *f));

#endif
