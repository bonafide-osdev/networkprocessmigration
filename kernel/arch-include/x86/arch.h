//              ---- arch.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "arch-init.h"

struct arch_cpu {
	struct thread *current_t; // what (struct thread *) is running
	struct task_stack *stack; // used in idt so we can access the stack
	u8 interrupt; // the interrupt number that got us here
	u8 apic_id; // now i can call you (returned by my_cpu_id())
	struct tss *tsspoint; // pointer to the TSS
};

struct arch_sys {
	u32 apic_addr; // the mem location of the apic
	u32 ioapic_addr; // the mem location of the io-apic
};
	
#define tsspoint system.cpu[my_cpu_id()].tsspoint

struct task_stack {
	// This is a little task stack. The things here are what get
	// pushed on by the interrupt handlers.

	// Don't change the order! It's pushed on like this by the code
	// in handlers.s.

	// save_state uses this space to call do_wait_kstack
	unsigned long ret_addr;
	// Stuff the handler pushes
	unsigned long gs;
	unsigned long fs;
	unsigned long es;
	unsigned long ds;
	unsigned long edi;
	unsigned long esi;
	unsigned long ebp;
	unsigned long orig_esp;
	unsigned long ebx;
	unsigned long edx;
	unsigned long ecx;
	unsigned long eax;
	unsigned long interrupt;

	// Stuff the processor pushes
	unsigned long error;
	unsigned long eip;
	unsigned long cs;
	unsigned long eflags;
	unsigned long esp;
	unsigned long ss;

	// The end of the structure
	unsigned long end;
};

struct tss{
	unsigned long prev;
	unsigned long esp0;
	unsigned long ss0;
	unsigned long esp1;
	unsigned long ss1;
	unsigned long esp2;
	unsigned long ss2;
	unsigned long cr3;
	unsigned long eip;
	unsigned long eflags;
	unsigned long eax;
	unsigned long ecx;
	unsigned long edx;
	unsigned long ebx;
	unsigned long esp;
	unsigned long ebp;
	unsigned long esi;
	unsigned long edi;
	unsigned long es;
	unsigned long cs;
	unsigned long ss;
	unsigned long ds;
	unsigned long fs;
	unsigned long gs;
	unsigned long LDT;
	unsigned short trap;
  unsigned short IO_map;
};

typedef struct{
	unsigned short limit1;
	unsigned short base3;
	unsigned char base2;
	unsigned char access;
	unsigned char gran_lim2;
	unsigned char base1;
} __attribute__ ((packed)) gdt_descriptor;

extern gdt_descriptor tss_area[256];
