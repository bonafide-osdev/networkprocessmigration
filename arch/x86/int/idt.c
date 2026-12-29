//              ---- idt.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "../local.h"
#include "local.h"

extern u32 *next_kstack;
lock kstack_lock = initial_lock;

// handlers.s now contains a complete IDT with 256 handlers.
// init_idt now just has to set the permissions on the interrupts
// (which ones can be called from user mode)
bool __attribute__((section("init"))) idt_init(void){
	int i;

	// Load the IDTR
	init_idt_asm();

	// We leave the IRQs to irq.c
	// Syscall handlers can be called from user mode
	for (i = 0x40; i < 0x80; i++)
		idt_enable_user_mode(i);

	// IPI to re-schedule
	idt_enable_kernel_mode(0x80);
	// Processor interrupts can only be called from kernel mode...
	for (i = 0; i < 32; i++)
		idt_enable_kernel_mode(i);

	return true;
}

// somewhere to put a breakpoint
static void __attribute__((noinline)) stop(void) {
	__asm__ volatile("");
}

void do_print(void){
	debug_printf("CPU%i (BEFORE):\nss = 0x%x\teflags = 0x%x\n"
		"error = 0x%x\tinterrupt = 0x%x\n"
		"eax = 0x%x\tebx = 0x%x\necx = 0x%x\tedx = 0x%x\n"
		"esp = 0x%x\tebp = 0x%x\nesi = 0x%x\tedi = 0x%x\n"
		"cs = 0x%x\teip = 0x%x\n"
		"cr2 = 0x%x\tcr3 = 0x%x\nthread 0x%p\tof 0x%p\n",
		my_cpu_id(),
		curr_stack->ss,
		curr_stack->eflags,
		curr_stack->error,
		curr_stack->interrupt,
		curr_stack->eax,
		curr_stack->ebx,
		curr_stack->ecx,
		curr_stack->edx,
		curr_stack->esp,
		curr_stack->ebp,
		curr_stack->esi,
		curr_stack->edi,
		curr_stack->cs,
		curr_stack->eip,
		read_cr2(),
		read_cr3(),
		(void *)running_thread(),
		(void *)(running_thread() ? running_proc() : NULL)
		);
	if(paging_phys_addr(curr_stack->eip) != 0){
		const u8 *code = (const u8 *)curr_stack->eip;
		debug_printf("[eip] =");
		for(int i = 0; i < 4 && ((pointer)&code[i] % PAGE_SIZE != 0 || i == 0); i++){
			debug_printf(" 0x%x", code[i]);
		}
		debug_printf("\n");
	}
	if(!(curr_stack->cs & 3)){ // it was the kernel
		size_t offset;
		const char *name = ksyms_getsym(curr_stack->eip, &offset);
		debug_printf("0x%x <%s+0x%x>, called by:\n", curr_stack->eip, name, (pointer)offset);
		debug_backtrace(curr_stack->ebp);
	}
}

void program_fault(void){
	bool program = (curr_stack->cs & 3) && running_thread() != NULL;
	if(program){
		debug_printf("'%s' has crashed (interrupt 0x%x)\n", running_proc()->description, curr_stack->interrupt);
	}else{
		debug_printf("DIDNT UNDERSTAND 0x%x\n", curr_stack->interrupt);
	}
	do_print();
	stop();
	if(!program){
		fail();
	}
	// (all of it ends, as its other threads could wait for this one for ever)
	process_kill(running_proc());
}

void arch_syscall(void){
	pointer ret = syscall_do(curr_stack->interrupt - 0x40, curr_stack->eax, curr_stack->esi, curr_stack->ecx, curr_stack->edx, curr_stack->edi);
	// (it can end itself, or need the registers for when it does this again)
	if(running_thread() != NULL && !running_thread()->again){
		curr_stack->eax = ret;
	}
}

// Where the running thread was when its turn started, until something interrupts it
static pointer turn_start = 0;

// 'stack' is where the task's state was saved, and what it returns is where the
// one to go to is
u32 interrupt_handler(u32 stack) {
	tss_area[my_cpu_id()].access &= 0xfd;
	next_kstack = (u32 *)kstack_alloc(); // get another kernel stack ready
	task_stack_t *outer_stack = curr_stack; // (in case we interrupted a handler)
	bool outer_switch = switch_threads;
	current_int = *((u32 *)(stack + 48));
	bool is_pagefault = (current_int == 0xE);
	curr_stack = (task_stack_t *)(stack - 4);
	switch_threads = false;
	const bool has_run = (running_thread() == NULL || curr_stack->eip != turn_start);
	turn_start = 0;
	release_lock(&kstack_lock);
/*	debug_printf("ENTERED INTERRUPT HANDLER!!!!!!\n");
*/
	
//	debug_printf("curr_stack = %x\n", stack);

	
	if(current_int >= 0x20 && current_int < 0x30){
		irq_handler(current_int - 0x20);
		// (one that hasn't run yet goes first. When devices share an IRQ, a driver that it isn't for
		// waits again, and it comes again at once: the driver that it is for has to run to stop it)
		switch_threads = has_run;
	} else if(current_int >= MESSAGE_INT && current_int < MESSAGE_INT + MESSAGE_IRQS){
		irq_handler(current_int - MESSAGE_INT + WIRED_IRQS);
		switch_threads = true;
	} else if(current_int >= 0x40 && current_int < 0x80){
		arch_syscall();
	} else switch(current_int){
		case 0xE:
			pagefault_handler();
			break;
		case 0x7:
			if(curr_stack->cs & 3){
				fpu_use();
			}else{ // (the kernel doesn't use it)
				program_fault();
			}
			break;
		case 0x10:
		case 0x13:
			fpu_fault();
			break;
		case APIC_LINT1_INT:
		case APIC_ERROR_INT:
			apic_eoi(); // (nothing uses them yet)
			break;
		case APIC_SPURIOUS_INT: // (an IRQ that was turned off just as it came)
			break;
		default:
			program_fault();
			break;
	}
	if(switch_threads){
		fpu_save();
		task_switch();
		fpu_restore();
		turn_start = curr_stack->eip;
	}
	while(grab_lock(&kstack_lock)) ;
	
	stack = (u32)curr_stack + 4;
	if(is_pagefault){
		// A handler can cause one, and still needs its own stack after it
		curr_stack = outer_stack;
		switch_threads = outer_switch;
	}
	kstack_free((pointer)next_kstack);
	return stack;
}
