/**
 * @file src/kernel/gdt.c
 * @brief GDT, TSS and user selectors
 */
#include "gdt.h"
#include "lp/hal.h"

typedef struct {
    UINT32 reserved0;
    UINT64 rsp0;
    UINT64 rsp1;
    UINT64 rsp2;
    UINT64 reserved1;
    UINT64 ist1;
    UINT64 ist2;
    UINT64 ist3;
    UINT64 ist4;
    UINT64 ist5;
    UINT64 ist6;
    UINT64 ist7;
    UINT64 reserved2;
    UINT16 reserved3;
    UINT16 iomap_base;
} __attribute__((packed)) Tss;

typedef struct {
    UINT16 limit;
    UINT64 base;
} __attribute__((packed)) Gdtr;

#define GDT_MAX 64

static UINT64 gGdt[GDT_MAX];
static Tss    gTss;
static Gdtr   gGdtr;
static UINT8  gDfStack[8192] __attribute__((aligned(16)));

UINT16 gGdtUserCs;
UINT16 gGdtUserDs;
static UINT16 gTssSel;

static void set_desc(int i, UINT32 base, UINT32 limit, UINT8 access, UINT8 flags)
{
    UINT64 d = 0;
    d |= (UINT64)(limit & 0xFFFF);
    d |= (UINT64)(base & 0xFFFFFF) << 16;
    d |= (UINT64)access << 40;
    d |= (UINT64)((limit >> 16) & 0x0F) << 48;
    d |= (UINT64)(flags & 0x0F) << 52;
    d |= (UINT64)((base >> 24) & 0xFF) << 56;
    gGdt[i] = d;
}

void gdt_init(void)
{
    Gdtr fw;
    UINTN n, i;
    UINTN ucode, udata, tss;
    UINT8 *p;
    UINT16 kcs, kds;

    for (i = 0; i < GDT_MAX; ++i) gGdt[i] = 0;
    cpu_sgdt(&fw);
    n = ((UINTN)fw.limit + 1) / 8;
    if (n > GDT_MAX - 3) n = GDT_MAX - 3;
    if (n < 1) n = 1;
    {
        const UINT64 *src = (const UINT64*)(UINTN)fw.base;
        for (i = 0; i < n; ++i) gGdt[i] = src[i];
    }

    ucode = n;
    udata = n + 1;
    tss   = n + 2;

    p = (UINT8*)&gTss;
    for (i = 0; i < sizeof(gTss); ++i) p[i] = 0;
    gTss.ist1 = (UINT64)(UINTN)(gDfStack + sizeof(gDfStack));
    gTss.iomap_base = (UINT16)sizeof(Tss);

    set_desc((int)ucode, 0, 0xFFFFF, 0xFA, 0xA);
    set_desc((int)udata, 0, 0xFFFFF, 0xF2, 0xC);
    set_desc((int)tss, (UINT32)(UINTN)&gTss,
             (UINT32)(sizeof(Tss) - 1), 0x89, 0x0);
    gGdt[tss + 1] = 0;

    gGdtUserCs = (UINT16)((ucode << 3) | 3);
    gGdtUserDs = (UINT16)((udata << 3) | 3);
    gTssSel = (UINT16)(tss << 3);

    gGdtr.limit = (UINT16)((tss + 2) * 8 - 1);
    gGdtr.base  = (UINT64)(UINTN)gGdt;

    kcs = cpu_read_cs();
    kds = cpu_read_ss();
    cpu_load_gdt(&gGdtr, kcs, kds);
    cpu_ltr(gTssSel);

    serial_write("gdt: ready\n");
    serial_write("gdt: user cs=");
    { char b[5]; UINTN v = gGdtUserCs; int k;
      for (k = 0; k < 4; ++k) b[k] = "0123456789abcdef"[(v >> ((3 - k) * 4)) & 0xF];
      b[4] = 0; serial_write(b); serial_write("\n"); }
}

void tss_set_rsp0(UINT64 rsp0)
{
    gTss.rsp0 = rsp0;
}

UINT16 gdt_user_cs(void) { return gGdtUserCs; }
UINT16 gdt_user_ds(void) { return gGdtUserDs; }
