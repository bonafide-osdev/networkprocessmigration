//              ---- idt.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "../local.h"
#include "local.h"

u32 *stack_addr;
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

static void do_print(void){
	print("CPU%li (BEFORE):\nss = 0x%lx\tesp = 0x%lx\teflags = 0x%lx\n"
		"cs = 0x%lx\teip = 0x%lx\n"
		"error = 0x%lx\tinterrupt = 0x%lx\n"
		"eax = 0x%lx\tebx = 0x%lx\tecx=0x%lx\tedx=0x%lx\n"
		"cr2=0x%p\tthread 0x%p\n",
		my_cpu_id(),
		curr_stack->ss,
		curr_stack->esp,
		curr_stack->eflags,
		curr_stack->cs,
		curr_stack->eip,
		curr_stack->error,
		curr_stack->interrupt,
		curr_stack->eax,
		curr_stack->ebx,
		curr_stack->ecx,
		curr_stack->edx,
		read_cr2(),
		running_thread()
		);
}

int interrupt_handler(void) {
	tss_area[my_cpu_id()].access &= 0xfd;
	next_kstack = (u32 *)kstack_alloc(); // get another kernel stack ready
	struct task_stack *outer_stack = curr_stack; // (in case we interrupted a handler)
	current_int = *((u32 *)((pointer)stack_addr + 48));
	bool is_pagefault = (current_int == 0xE);
	curr_stack = (struct task_stack *)((pointer)stack_addr - 4);
	release_lock(&kstack_lock);
/*	print("ENTERED INTERRUPT HANDLER!!!!!!\n");
*/
	
//	print("curr_stack = %x\n", (pointer)stack_addr);

	
	if(current_int >= 0x20 && current_int < 0x30){
		if(current_int != 0x20){ // (the timer would swamp everything else)
			print("irq %i\n",current_int - 0x20);
		}
		irq_handler(current_int - 0x20);
	} else if(current_int >= 0x30 && current_int < 0x50){
		print("syscall %i\n",current_int - 0x30);
		curr_stack->eax = syscall_do(current_int - 0x30, curr_stack->eax, curr_stack->ebx, curr_stack->ecx, curr_stack->edx);
	} else switch(current_int){
		case 0xE:
			pagefault_handler();
			break;
		default:
			print("DIDNT UNDERSTAND 0x%x\n",current_int);
			do_print();
			stop();
			break;
	}
	while(grab_lock(&kstack_lock)) ;
	
	stack_addr = (u32 *)((u32)curr_stack + 4);
	if(is_pagefault){
		// A handler can cause one, and still needs its own stack after it
		curr_stack = outer_stack;
	}
	kstack_free((pointer)next_kstack);
	// Tell handler.s we want to save this kstack.
	return 1;
}
