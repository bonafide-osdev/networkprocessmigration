//              ---- bfos-arch.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-arch-init.h"

typedef struct arch_cpu_s {
	struct thread_s *current_t; // what thread is running
	struct task_stack_s *stack; // used in idt so we can access the stack
	u8 interrupt; // the interrupt number that got us here
	u8 apic_id; // now i can call you (returned by my_cpu_id())
	struct tss_s *tsspoint; // pointer to the TSS
	bool switch_thread; // whether to switch threads when the interrupt's dealt with
} arch_cpu_t;

typedef struct arch_sys_s {
	u32 apic_addr; // the mem location of the apic
	u32 ioapic_addr; // the mem location of the io-apic
} arch_sys_t;
	
#define tsspoint system.cpu[my_cpu_id()].tsspoint

typedef struct task_stack_s {
	// This is a little task stack. The things here are what get
	// pushed on by the interrupt handlers.

	// Don't change the order! It's pushed on like this by the code
	// in handlers.s.

	// save_state uses this space to call do_wait_kstack
	u32 ret_addr;
	// Stuff the handler pushes
	u32 gs;
	u32 fs;
	u32 es;
	u32 ds;
	u32 edi;
	u32 esi;
	u32 ebp;
	u32 orig_esp;
	u32 ebx;
	u32 edx;
	u32 ecx;
	u32 eax;
	u32 interrupt;

	// Stuff the processor pushes
	u32 error;
	u32 eip;
	u32 cs;
	u32 eflags;
	u32 esp;
	u32 ss;

	// The end of the structure
	u32 end;
} task_stack_t;

typedef struct task_fpu_s {
	u32 data[128]; // all the data from the fpu && sse (512bytes)
} __attribute__((aligned(16))) task_fpu_t;

// What a thread that isn't running has, that depends on the processor (see task/move.c)
#define ARCH_THREAD_SAVED \
	task_stack_t registers; \
	bool has_fpu; \
	task_fpu_t fpu; // (if it's used it)

// Programs print to this I/O port, which only bochs and qemu have
#define DEBUG_PORT 0xE9
#define TSS_PORTS (DEBUG_PORT / 8 + 2) // (the last byte has to be all 1s)

typedef struct tss_s {
	u32 prev;
	u32 esp0;
	u32 ss0;
	u32 esp1;
	u32 ss1;
	u32 esp2;
	u32 ss2;
	u32 cr3;
	u32 eip;
	u32 eflags;
	u32 eax;
	u32 ecx;
	u32 edx;
	u32 ebx;
	u32 esp;
	u32 ebp;
	u32 esi;
	u32 edi;
	u32 es;
	u32 cs;
	u32 ss;
	u32 ds;
	u32 fs;
	u32 gs;
	u32 LDT;
	unsigned short trap;
	unsigned short IO_map; // where ports is
	unsigned char ports[TSS_PORTS]; // a bit for each I/O port: 0 is that any program can use it. (After the end is none of them)
} __attribute__ ((packed)) tss_t;

typedef struct{
	unsigned short limit1;
	unsigned short base3;
	unsigned char base2;
	unsigned char access;
	unsigned char gran_lim2;
	unsigned char base1;
} __attribute__ ((packed)) gdt_descriptor;

extern gdt_descriptor tss_area[256];

void init_idt_asm(void);
#define idt_enable_user_mode(i) idt_set_permissions(i, 0xE)
#define idt_enable_kernel_mode(i) idt_set_permissions(i, 0x8)
void idt_set_permissions(int i, int perm);

// What the processor can do: a process can only be moved to one that can do all of that
void arch_features(u32 features[3]);
#define NET_ARCH 1 // which kind of machine this is, for other ones (they can only run the same programs)

#define PAGE_SIZE 4096
#define PAGE_MASK 0xFFFFF000
#define SHARE_SIZE 0x400000 // what one page table maps, which is what processes can share

#define KERNEL_END (0x8000000-1)
#define KERNEL_START 0x100000
#define PHYS_MEM_INFO 0x7800000

#define PMM_REFCOUNT_BASE PHYS_MEM_INFO
#define PMM_STACK_TOP 0x8000000-4
