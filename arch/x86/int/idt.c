//              ---- idt.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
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
	for (i = 0x30; i <= 0x4F; i++)
		idt_enable_user_mode(i);

	// But these ones aren't syscalls
	//idt_disable(0x38);
	//idt_disable(0x39);
	
	// IPI to re-schedule
	idt_enable_kernel_mode(0x50); 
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
	debug_printf("CPU%li (BEFORE):\nss = 0x%lx\teflags = 0x%lx\n"
		"error = 0x%lx\tinterrupt = 0x%lx\n"
		"eax = 0x%lx\tebx = 0x%lx\necx = 0x%lx\tedx = 0x%lx\n"
		"esp = 0x%lx\tebp = 0x%lx\nesi = 0x%lx\tedi = 0x%lx\n"
		"cs = 0x%lx\teip = 0x%lx\n"
		"cr2 = 0x%lx\tcr3 = 0x%lx\nthread 0x%p\tof 0x%p\n",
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
	if(curr_stack->eip < KERNEL_END){
		size_t offset;
		const char *name = ksyms_getsym(curr_stack->eip, &offset);
		debug_printf("0x%lx <%s+0x%lx>, called by:\n", curr_stack->eip, name, (pointer)offset);
		debug_backtrace(curr_stack->ebp);
	}
}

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
	release_lock(&kstack_lock);
/*	debug_printf("ENTERED INTERRUPT HANDLER!!!!!!\n");
*/
	
//	debug_printf("curr_stack = %x\n", stack);

	
	if(current_int >= 0x20 && current_int < 0x30){
		irq_handler(current_int - 0x20);
		switch_threads = true;
	} else if(current_int >= 0x30 && current_int < 0x50){
		pointer ret = syscall_do(current_int - 0x30, curr_stack->eax, curr_stack->ebx, curr_stack->ecx, curr_stack->edx);
		curr_stack->eax = ret; // (after it, as the thread can end itself)
	} else switch(current_int){
		case 0x6:
		case 0xD:
			do_print();
			fail();
			break;
		case 0xE:
			pagefault_handler();
			break;
		default:
			debug_printf("DIDNT UNDERSTAND 0x%x\n",current_int);
			do_print();
			stop();
			break;
	}
	if(switch_threads){
		task_switch();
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
