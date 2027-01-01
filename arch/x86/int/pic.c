//              ---- pic.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "../local.h"
#include "local.h"

kernel_irq_handler irq_handlers[IRQS];
static thread_queue_t irq_queue[IRQS]; // what's waiting for each one
static bool irq_missed[IRQS]; // there's been one, when nothing was
static bool irq_wanted[IRQS]; // something has waited for it before
bool use_pic = false;

// PCI devices can share an IRQ, so theirs last until they've been dealt with. The
// others are only there for a moment. The BIOS sets these registers to say which
// are which, a bit for each (the pic uses them itself)
#define ELCR_1 0x4D0
#define ELCR_2 0x4D1
#define NEVER_LEVEL 0x2107 // (the timer, keyboard, second pic, clock and FPU)
static u16 level_irqs = 0;

static void __attribute__((section("init"))) find_level_irqs(void){
	u16 elcr = inportb(ELCR_1) | (inportb(ELCR_2) << 8);
	if((elcr & NEVER_LEVEL) == 0){ // (or it doesn't have them)
		level_irqs = elcr;
	}
}

bool irq_is_level(u8 irq){
	return irq < WIRED_IRQS && (level_irqs & (1 << irq)) != 0;
}

static void pic_reset(void){
	outportb(0x20,0x20);
	outportb(0xA0,0x20);
}

// (one that's a message doesn't have a wire to turn off, but the device only sends each one once)
static void mask_irq(u8 irq) {
	if(irq >= WIRED_IRQS) return;
	if(!use_pic){
		ioapic_intoff(irq);
	}else{
		if (irq < 8)
			outportb(0x21, inportb(0x21) | (1 << irq));
		else
			outportb(0xA1, inportb(0xA1) | (1 << (irq - 8)));
	}
}

static void unmask_irq(u8 irq) {
	if(irq >= WIRED_IRQS) return;
	if(use_pic){
		if (irq < 8)
			outportb(0x21, inportb(0x21) & ~(1 << irq));
		else
			outportb(0xA1, inportb(0xA1) & ~(1 << (irq - 8)));
	}else{
		ioapic_inton(irq);
	}
}

void irq_handler(u32 irq) {
	if(irq_handlers[irq] == NULL){ // (or it's the kernel's)
		cpuid_random_event(irq);
		bool missed = (irq_queue[irq].first == NULL);
		if(!irq_wanted[irq] && !irq_missed[irq]){ // (say so once)
			debug_printf("Got IRQ %i, which nothing has waited for\n", irq);
		}
		if(missed || irq_is_level(irq)){
			// It's off until something waits for it again, as a device can keep
			// asking until it's dealt with. (The ioapic forgets those that come
			// while it's off, unless they're the sort that last, but one's enough)
			irq_missed[irq] = missed;
			mask_irq(irq);
		}
		// (A driver that's busy with the last one will ask again: a keyboard's arrow keys send
		// two codes, for one)
		wake_threads_first(&irq_queue[irq]); // (just the once: they wait again)
	}else if(irq == 0){
		cpuid_random_tick();
	}
	if(use_pic)
		pic_reset();
	else{
		apic_eoi();
	}
	if(irq_handlers[irq] != NULL){
		irq_handlers[irq](irq);
	}
}

bool __attribute__((section("init"))) pic_init(void) {
	int i;
	use_pic = true;
	find_level_irqs();
	cpuid_random_init();
	// Program the PIC
	outportb(0x20, 0x11);
	outportb(0xa0, 0x11);
	outportb(0x21, 0x20);
	outportb(0xa1, 0x28);
	outportb(0x21, 0x04);
	outportb(0xa1, 0x02);
	outportb(0x21, 0x01);
	outportb(0xa1, 0x01);

	// Enable the interrupt handlers
	for (i = 0x20; i < 0x30; i++)
		idt_enable_kernel_mode(i);	

	// Leave only IRQ 2 enabled
	outportb(0x21, 0xFF);
	outportb(0xA1, 0xFF);
	unmask_irq(2);

	// And, er, switch on the PIC
	pic_reset();

	// Reset the IRQ handler thingies
	for (i = 0; i < IRQS; i++) {
		irq_handlers[i] = NULL;
		irq_queue[i].first = irq_queue[i].last = NULL;
		irq_missed[i] = false;
	}
	return true; // we should be checking, but ive never known it to fail
}

void disable_pic(void) {
	outportb(0x21, 0xFF);
	outportb(0xA1, 0xFF);
	use_pic = false;
}

bool pit_init(void){
	outportb(0x43, 0x34);
	outportb(0x40, (0x1234dd / 100) % 256);
	outportb(0x40, (0x1234dd / 100) / 256);
	return true;
}

void set_kernel_irq(u8 irq, kernel_irq_handler proc) {
	irq_handlers[irq] = proc;
	unmask_irq(irq);
}

bool wait_irq(pointer irq){
	if(irq == 0 || irq >= IRQS || irq_handlers[irq] != NULL) return false; // (it's the kernel's)
	if(irq >= WIRED_IRQS && use_pic) return false; // (they go to the apic)
	running_proc()->tied |= tied_irq;
	irq_wanted[irq] = true;
	unmask_irq(irq);
	if(irq_missed[irq]){
		irq_missed[irq] = false;
	}else{
		wait_on(&irq_queue[irq]);
	}
	return true;
}

#define MESSAGE_ADDRESS 0xFEE00000 // (whichever address the apic's registers have been moved to)

bool irq_message(pointer irq, struct irq_msg *message){
	if(use_pic || irq < WIRED_IRQS || irq >= IRQS) return false;
	message->address = MESSAGE_ADDRESS | (system.cpu[0].apic_id << 12);
	message->data = MESSAGE_INT + irq - WIRED_IRQS;
	message->zero = 0;
	return true;
}
