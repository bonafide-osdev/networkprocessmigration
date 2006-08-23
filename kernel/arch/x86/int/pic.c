//              ---- pic.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

thread_t *task_pt[16];
kernel_irq_handler irq_handlers[16];
bool use_pic = false;

static void reset_pic(void){
	outportb(0x20,0x20);
	outportb(0xA0,0x20);
}

static void mask_irq(u8 irq) {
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
	if(use_pic){
		if (irq < 8)
			outportb(0x21, inportb(0x21) & ~(1 << irq));
		else
			outportb(0xA1, inportb(0xA1) & ~(1 << (irq - 8)));
	}else{
		ioapic_inton(irq);
	}
}

void irq_handler(unsigned long irq) {
	// If IRQ handlers are separate tasks we should keep the
	// PIC enabled as much as we can. The separate devices will
	// still be disabled anyway so it doesn't matter about getting
	// interrupts before the task's ready.
	if(use_pic)
		reset_pic();
	else{
		apic_eoi();
	}
	
	if(irq != 0)
		print("Got IRQ %li\n", irq);

	// First of all check if the kernel wants to do anything with it
	if (irq_handlers[irq])
		irq_handlers[irq](irq);

	// then wake the thread that's waiting for it (just the once: it waits again)
	if(task_pt[irq] != NULL){
		enqueue_thread(task_pt[irq], finished_yesterday);
		task_pt[irq] = NULL;
		if(irq_handlers[irq] == 0){ // only mask if the kernel's NOT using it too
			mask_irq(irq);
		}
	}
}

bool __attribute__((section("init"))) pic_init(void) {
	int i;
	use_pic = true;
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
	reset_pic();

	// Reset the IRQ handler thread id thingies
	for (i = 0; i < 16; i++) {
		irq_handlers[i] = (void *)0;
		task_pt[i] = NULL;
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

void set_irq(u8 irq, thread_t *t) {
	if (irq == 0 || irq > 15) return;
		
	task_pt[irq] = t;
	
	//enqueue_self(0);

	unmask_irq(irq);
}
