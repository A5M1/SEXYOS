/**
 * @file src/kernel/intr.c
 * @brief IDT and interrupt dispatch
 */
#include "asm.h"
#include "efi_types.h"
#include "gdt.h"
#include "syscall.h"

typedef struct __attribute__((packed)) {
	UINT16 Limit;
	UINT64 Base;
} IdtRegister;

typedef struct {
	UINT16 OffsetLow;
	UINT16 Selector;
	UINT8 Ist;
	UINT8 Type;
	UINT16 OffsetMiddle;
	UINT32 OffsetHigh;
	UINT32 Reserved;
} IdtGate;

typedef struct InterruptFrame {
	UINT64 r15, r14, r13, r12, r11, r10, r9, r8;
	UINT64 rdi, rsi, rbp, rbx, rdx, rcx, rax;
	UINT64 Vector, ErrorCode;
	UINT64 Rip, Cs, RFlags, Rsp, Ss;
} InterruptFrame;

static EFI_SYSTEM_TABLE *gST;
static IdtGate gIDT[256] __attribute__((aligned(16)));
static IdtGate gOldIDT[256] __attribute__((aligned(16)));
static volatile UINT64 gExceptionCount;
static volatile int gExceptionActive;
static void(LP_API *gUserFaultHandler)(struct InterruptFrame *f);
extern void isr_stub_33(void);
void hid_irq_handler(void);

void intr_set_user_fault_handler(void(LP_API *fn)(struct InterruptFrame *f)) { gUserFaultHandler = fn; }

static const char *gExceptionNames[32] = {"divide error",
										  "debug",
										  "non-maskable interrupt",
										  "breakpoint",
										  "overflow",
										  "bound range",
										  "invalid opcode",
										  "device not available",
										  "double fault",
										  "coprocessor segment overrun",
										  "invalid TSS",
										  "segment not present",
										  "stack fault",
										  "general protection fault",
										  "page fault",
										  "reserved",
										  "x87 floating point",
										  "alignment check",
										  "machine check",
										  "SIMD floating point",
										  "virtualization",
										  "control protection",
										  "reserved",
										  "reserved",
										  "reserved",
										  "reserved",
										  "reserved",
										  "reserved",
										  "hypervisor injection",
										  "VMM communication",
										  "security",
										  "reserved"};

static void out16(const CHAR16 *s) {
	if (gST)
		gST->ConOut->OutputString(gST->ConOut, s);
}

static void hex64(UINT64 value) {
	CHAR16 hex[] = L"0123456789ABCDEF";
	CHAR16 buf[19];
	int i;
	buf[0] = L'0';
	buf[1] = L'x';
	for (i = 0; i < 16; ++i)
		buf[2 + i] = hex[(value >> ((15 - i) * 4)) & 0xF];
	buf[18] = 0;
	out16(buf);
}

static void dec64(UINT64 value) {
	CHAR16 buf[21];
	int i = 20;
	buf[i] = 0;
	if (!value) {
		out16(L"0");
		return;
	}
	while (value && i > 0) {
		buf[--i] = (CHAR16)(L'0' + (value % 10));
		value /= 10;
	}
	out16(&buf[i]);
}

void intr_init(void) {
	IdtRegister idtr;
	UINTN bytes;
	int i;

	serial_write("intr: sidt\r\n");
	cpu_sidt(&idtr);
	bytes = (UINTN)idtr.Limit + 1;
	if (bytes > sizeof(gIDT))
		bytes = sizeof(gIDT);
	serial_write("intr: copying firmware idt\r\n");
	memcpy(gOldIDT, (void *)(UINTN)idtr.Base, bytes);
	memcpy(gIDT, gOldIDT, bytes);

	serial_write("intr: fw gate sel 0x20=");
	{
		char b[5];
		UINTN v = gIDT[0x20].Selector;
		int k;
		for (k = 0; k < 4; ++k)
			b[k] = "0123456789abcdef"[(v >> ((3 - k) * 4)) & 0xF];
		b[4] = 0;
		serial_write(b);
		serial_write("\n");
	}

	serial_write("intr: installing stubs\r\n");
	for (i = 0; i < 32; ++i) {
		UINTN addr = (UINTN)isr_stub_table[i];
		gIDT[i].OffsetLow = (UINT16)(addr & 0xFFFF);
		gIDT[i].Selector = cpu_read_cs();
		gIDT[i].Ist = 0;

		gIDT[i].Type = (i == 3 || i == 4) ? 0xEE : 0x8E;
		gIDT[i].OffsetMiddle = (UINT16)((addr >> 16) & 0xFFFF);
		gIDT[i].OffsetHigh = (UINT32)(addr >> 32);
		gIDT[i].Reserved = 0;
	}

	{
		UINTN addr = (UINTN)isr_stub_33;
		gIDT[33].OffsetLow = (UINT16)(addr & 0xFFFF);
		gIDT[33].Selector = cpu_read_cs();
		gIDT[33].Ist = 0;
		gIDT[33].Type = 0x8E;
		gIDT[33].OffsetMiddle = (UINT16)((addr >> 16) & 0xFFFF);
		gIDT[33].OffsetHigh = (UINT32)(addr >> 32);
		gIDT[33].Reserved = 0;
	}

	{
		UINTN addr = (UINTN)int80_entry;
		gIDT[0x80].OffsetLow = (UINT16)(addr & 0xFFFF);
		gIDT[0x80].Selector = cpu_read_cs();
		gIDT[0x80].Ist = 0;
		gIDT[0x80].Type = 0xEE;
		gIDT[0x80].OffsetMiddle = (UINT16)((addr >> 16) & 0xFFFF);
		gIDT[0x80].OffsetHigh = (UINT32)(addr >> 32);
		gIDT[0x80].Reserved = 0;
	}

	idtr.Limit = (UINT16)(sizeof(gIDT) - 1);
	idtr.Base = (UINT64)(UINTN)gIDT;
	serial_write("intr: lidt\r\n");
	cpu_lidt(&idtr);
	serial_write("intr: ready\r\n");
}

void intr_test_break(void) { __asm__ volatile("int3"); }

static void serial_hex(UINT64 value) {
	char buf[19];
	int i;
	buf[0] = '0';
	buf[1] = 'x';
	for (i = 0; i < 16; ++i)
		buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
	buf[18] = 0;
	serial_write(buf);
}

void interrupt_dispatch(InterruptFrame *f) {
	if (f->Vector == 33) {
		hid_irq_handler();
		return;
	}
	if (gExceptionActive)
		for (;;)
			cpu_hlt();
	gExceptionActive = 1;
	++gExceptionCount;

	out16(L"\r\n[exception] ");
	dec64(f->Vector);
	out16(L" ");
	if (f->Vector < 32) {
		const char *name = gExceptionNames[f->Vector];
		while (*name)
			out16((const CHAR16[]){(CHAR16)*name++, 0});
	}
	serial_write("EXC vector=");
	serial_hex(f->Vector);
	serial_write(" error=");
	serial_hex(f->ErrorCode);
	serial_write(" rip=");
	serial_hex(f->Rip);
	serial_write(" cr2=");
	serial_hex(cpu_read_cr2());
	serial_write("\n");

	out16(L" error=");
	hex64(f->ErrorCode);
	out16(L" rip=");
	hex64(f->Rip);
	out16(L" cs=");
	hex64(f->Cs);
	out16(L" rflags=");
	hex64(f->RFlags);

	if (f->Vector == 3) {
		out16(L"  (breakpoint acknowledged)\r\n");
		serial_write("[exception] breakpoint acknowledged\r\n");
		gExceptionActive = 0;
		return;
	}

	if ((f->Cs & 3) == 3) {
		if (gUserFaultHandler) {
			gExceptionActive = 0;
			gUserFaultHandler(f);
			return;
		}
		serial_write("user fault: no handler installed\n");
	}

	out16(L"\r\n[fatal] system halted\r\n");
	serial_write("EXC fatal, halted\n");
	for (;;)
		cpu_hlt();
}
