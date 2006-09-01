//              ---- io_apic.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

static u32 read_ioapic(u32 reg)
{
   volatile u32 *ioapic = (volatile u32*)system.arch.ioapic_addr;
   ioapic[0] = reg;
   return ioapic[4];
}

static void write_ioapic(u32 reg, u32 value)
{
   volatile u32 *ioapic = (volatile u32*)system.arch.ioapic_addr;
   ioapic[0] = reg;
   ioapic[4] = value;
}

bool __attribute__((section("init"))) ioapic_init(void){
	if(system.arch.ioapic_addr == 0){ // it hasnt been found
		debug_printf("ioapic: doesnt have a valid address\n");
		return false;
	}
	pointer temp = system.arch.ioapic_addr;
	system.arch.ioapic_addr = (pointer)mm_valloc(4096);
	paging_map(system.arch.ioapic_addr, temp, WRITABLE | PRESENT);
	disable_pic(); // the IRQs come here now
	int i;

	
	struct ioapic_route route;
	route.lower.bitfield.dest_mode = 0;
	route.lower.bitfield.mask = 0;
	route.dest.physical.physical_dest = 0;
	route.lower.bitfield.delivery_mode = 0;
	route.lower.bitfield.polarity = 0;
	route.lower.bitfield.trigger = 0;
	route.lower.bitfield.vector = 0x20; // remap it to where the pic would send it normally
	idt_enable_kernel_mode(0x20);	
	write_ioapic(0x11 + irq_redirect[0]*2, route.dest.upper); // first lets enable the timer interrupt
	write_ioapic(0x10 + irq_redirect[0]*2, route.lower.whole);
	
	route.lower.bitfield.mask = 1;
	for(i = 1; i < 16; i++){ // now lets turn everything else off (for now)
		if(irq_redirect[i] == irq_redirect[0]) continue; // the timer took its pin
		route.lower.bitfield.vector = 0x20 + i; // remap it to where the pic would send it normally
		idt_enable_kernel_mode(0x20 + i);	
		write_ioapic(0x11+(irq_redirect[i]*2), route.dest.upper);
		write_ioapic(0x10+(irq_redirect[i]*2), route.lower.whole);
	}
	
	return true;
}

void ioapic_inton(u8 irq){
	if(irq >= 16){
		debug_printf("IOAPIC: trying to turn on irq %i which is too high\n",irq);
		return;
	}
	struct ioapic_route route;
	route.dest.upper = read_ioapic(0x11+irq_redirect[irq]*2);
	route.lower.whole = read_ioapic(0x10+irq_redirect[irq]*2);
	route.lower.bitfield.mask = 0; // turn it on (stop masking)
	write_ioapic(0x11+(irq_redirect[irq]*2), route.dest.upper);
	write_ioapic(0x10+(irq_redirect[irq]*2), route.lower.whole);
}

void ioapic_intoff(u8 irq){
	if(irq >= 16){
		debug_printf("IOAPIC: trying to turn on irq %i which is too high\n",irq);
		return;
	}
	struct ioapic_route route;
	route.dest.upper = read_ioapic(0x11+irq_redirect[irq]*2);
	route.lower.whole = read_ioapic(0x10+irq_redirect[irq]*2);
	route.lower.bitfield.mask = 1; // turn it off (start masking)
	write_ioapic(0x11+(irq_redirect[irq]*2), route.dest.upper);
	write_ioapic(0x10+(irq_redirect[irq]*2), route.lower.whole);
}
