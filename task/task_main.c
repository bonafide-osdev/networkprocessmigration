//              ---- task_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

pointer kstack_list[9]; // 9 stacks to use (should handle at least 4 proc's successfully) (the 9th is from the spare one in next_kstack to start with)
u8 kstack_usage; // which stacks are used/free

pointer kstack_alloc(void){
	int i=0;
	while(kstack_usage & 1 << (i)) i++;
	if(i < 8){
		kstack_usage |= (1 << i);
	}
	return kstack_list[i];
}

void kstack_free(pointer addr){
	int i;
	for(i = 0; i < 9; i++){
		if((kstack_list[i] & 0xFFFFF000) == (addr & 0xFFFFF000)) break;
	}
	if(i < 8){
		kstack_usage = kstack_usage & ~(1 << i);
	}
}

bool __attribute__((section("init"))) task_init(void){
	int i;
	kstack_usage = 0; // no stacks used
	for(i = 0; i < 8; i++){ // allocate and map all 8 stacks
		kstack_list[i] = (pointer)virt_valloc(PAGE_SIZE);
		paging_map((pointer)kstack_list[i], phys_alloc(), WRITABLE | PRESENT);
		kstack_list[i] += PAGE_SIZE - sizeof(pointer); // adjust to end of allocated area (stacks work backwards to normal memory)
	}
	kstack_list[8] = (pointer)next_kstack; // set it to the existing kstack
	// setup the process tree (really should find a better way)
	queues_init();
	return init_task();
}

void timer_interrupt(u8 irq) { // call me every 1/100th of a second
	//debug("timer fired\n");
	next_split_second();
	sched_tick();
}

void task_switch(void){
	thread_t *t = running_thread();
	// put myself at the end of the queue (could get run again straight away), unless i'm waiting
	if(t != NULL && t->queue == NULL && !t->parked){
		enqueue_thread(t);
	}
	process_collect(); // (which can wake some)
	do{
		running_thread() = find_runnable();
		if(running_thread() == NULL){
			arch_idle();
			return;
		}
		thread_load(running_thread());
		if(running_thread()->again){
			arch_syscall();
		}
	}while(running_thread()->again); // (it's still waiting, so on to the next one)
}
