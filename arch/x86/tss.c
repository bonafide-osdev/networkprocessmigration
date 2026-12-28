//              ---- tss.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

static void set_tss(void * tss, unsigned processor) {
	u32 tss_ptr = (u32)tss;
	tss_area[processor].limit1 = sizeof(tss_t) - 1; // (what's after ports would be part of it too)
	tss_area[processor].gran_lim2 = 0;
	tss_area[processor].base3 = tss_ptr & 0xFFFF;
	tss_area[processor].base2 = (tss_ptr >> 16) & 0xFF;
	tss_area[processor].base1 = (tss_ptr >> 24) & 0xFF;
}

static void load_tss(unsigned processor) {
	// This is the offset of the TSS entry in the GDT
	u32 offset = tss_offset + processor * 8;

	__asm__ volatile("ltr %%ax" : : "a"(offset));
}

bool __attribute__((section("init"))) init_tss(void){
	tsspoint = (tss_t *)virt_valloc(4096*3);
	paging_map((pointer)tsspoint, phys_alloc(), WRITABLE | PRESENT);
	paging_map(((pointer)tsspoint)+0x1000, phys_alloc(), WRITABLE | PRESENT);
	paging_map(((pointer)tsspoint)+0x2000, phys_alloc(), WRITABLE | PRESENT);

	tsspoint->prev = 0x00 & 0xFFFF;
	tsspoint->esp0 = 0x400400;
	tsspoint->ss0 = 0x10;
	tsspoint->esp1 = 0x00;
	tsspoint->ss1 = 0x00;
	tsspoint->esp2 = 0x00;
	tsspoint->ss2 = 0x00;
	tsspoint->cr3 = 0x00;
	tsspoint->eip = 0x00;
	tsspoint->eflags = 0x3200;
	tsspoint->eax = 0x00;
	tsspoint->ecx = 0x00;
	tsspoint->edx = 0x00;
	tsspoint->ebx = 0x00;
	tsspoint->esp = 0x00;
	tsspoint->ebp = 0x00;
	tsspoint->esi = 0x00;
	tsspoint->edi = 0x00;
	tsspoint->es = 0x23;
	tsspoint->cs = 0x1b;
	tsspoint->ss = 0x23;
	tsspoint->ds = 0x23;
	tsspoint->fs = 0x23;
	tsspoint->gs = 0x23;
	tsspoint->LDT = 0x0000;
	// (what has EFLAGS_PORTS can use all of them)
	tsspoint->IO_map = __builtin_offsetof(tss_t, ports);
	memset(tsspoint->ports, 0xFF, sizeof(tsspoint->ports));
	tsspoint->ports[DEBUG_PORT / 8] &= ~(1 << DEBUG_PORT % 8);

	set_tss(tsspoint, my_cpu_id());
	load_tss(my_cpu_id());
	return true;
}
