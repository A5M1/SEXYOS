/**
 * @file src/include/gdt.h
 * @brief gdt module for SexyOS.
 */
#ifndef SEXYOS_GDT_H
#define SEXYOS_GDT_H

#include "lp/types.h"

#define SEG_NULL   0x00
#define SEG_KCODE  0x08
#define SEG_KDATA  0x10

LP_API void   gdt_init(void);
LP_API void   tss_set_rsp0(UINT64 rsp0);
LP_API UINT16 gdt_user_cs(void);
LP_API UINT16 gdt_user_ds(void);

#endif
