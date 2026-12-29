//              ---- debug.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

static int serial_port = 0x3F8; /* Default = COM1 */

void __attribute__((section("init"))) debug_serial(void)
{
	
	outportb(serial_port + 1 , 0);		/* Turn off interrupts */
	outportb(serial_port + 3 , 0x80);	/* SET DLAB ON */
	
	/* Set Baud rate - Divisor Latch Low Byte */
	outportb(serial_port + 0 , 0x01); /* 115,200 BPS, as initldr and GRUB have */
		
	outportb(serial_port + 1 , 0x00);	/* Set Baud rate - Divisor Latch High Byte */
	outportb(serial_port + 3 , 0x03);	/* 8 Bits, No Parity, 1 Stop Bit */
	outportb(serial_port + 2 , 0xC7);	/* FIFO Control Register */
	outportb(serial_port + 4 , 0x0B);	/* Turn on DTR, RTS, and OUT2 */
	
}

static void serial_out(char c) {
	// Wait for FIFO to clear
	unsigned i = 0;
	while(!(inportb(serial_port + 5) & 0x20) && i < 1000000) {
		__asm__ volatile("pause");
		i++;
	}
	if (i < 1000000)
		outportb(serial_port, c);
}

void debug_char(char c){
	outportb(0xe9,c);
	if(serial_port) {
		serial_out(c);
		if (c == '\n') serial_out('\r');
	}
}

// The kernel's functions, in order of address (made by ksyms.awk)
struct ksym {
	pointer address;
	const char *name;
};
extern const struct ksym ksyms[];

// The function an address is in, and how far into it
const char *ksyms_getsym(pointer address, size_t *offset)
{
	const char *name = "?";
	*offset = 0;
	for(size_t i = 0; ksyms[i].address != 0 && ksyms[i].address <= address; i++) {
		name = ksyms[i].name;
		*offset = address - ksyms[i].address;
	}
	return name;
}

struct frame {
	struct frame *ebp;
	pointer ret;
	pointer arg[3]; // (if it has that many)
};

static bool is_frame(const struct frame *f)
{
	pointer p = (pointer)f;
	return p >= KERNEL_START && p < KERNEL_END - sizeof(struct frame) && p % sizeof(pointer) == 0 && paging_phys_addr(p) != 0;
}

// Print the functions that called each other, from the one with this ebp
// (0: from the caller)
void debug_backtrace(pointer ebp)
{
	const struct frame *f = (const struct frame *)ebp;
	if(f == NULL) {
		f = __builtin_frame_address(0);
	}
	/* Step through, until we hit ebp = 0 (set in start.s and handlers.s) */
	for(int i = 0; i < 30 && is_frame(f); i++, f = f->ebp) {
		size_t offset;
		const char *name = ksyms_getsym(f->ret, &offset);
		const struct frame *caller = f->ebp;
		debug_printf("0x%x <%s+0x%x>", f->ret, name, (pointer)offset);
		if(is_frame(caller)) {
			/* Its arguments are in the next stack frame */
			debug_printf(" (0x%x, 0x%x, 0x%x)", caller->arg[0], caller->arg[1], caller->arg[2]);
		}
		debug_printf("\n");
	}
}
