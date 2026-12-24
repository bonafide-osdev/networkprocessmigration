//              ---- process.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

void thread_load(thread_t *t){
	if(t->process->page_directory != read_cr3()){
		write_cr3(t->process->page_directory);
	}
	tsspoint->esp0 = (pointer)(&t->kernel_stack.end);
	if(t->process->kernel){
		curr_stack = (task_stack_t *)((u32)t->user_stack - 4);
	}else{
		curr_stack = (task_stack_t *)((u32)&t->kernel_stack);
	}
}

process_t *arch_process_create(bool kernel){
	int i;
	int slot;
	while(grab_lock(&system.p_lock)) ;
	slot = system.process_count;
	// make room for it in the list
	process_t **old_list = system.process, **new_list = virt_malloc(sizeof(process_t *) * (slot + 1));
	for(i = 0; i < slot; i++){
		new_list[i] = old_list[i];
	}
	system.process = new_list;
	if(old_list != NULL){
		virt_free((pointer)old_list);
	}
	system.process_count++;
	process_at(slot) = virt_malloc(sizeof(process_t));
	process_at(slot)->thread = NULL; // no threads
	process_at(slot)->priority = finished_soon; // default
	process_at(slot)->caps = cap_create_table(); // setup a cap_table (a page of them)
	set_description(process_at(slot), "a program"); // (until it says)
	process_at(slot)->ports = NULL; // no ports
	process_at(slot)->rtc = 0; // no threads yet
	process_at(slot)->page_faults = 0; // no page faults yet
	process_at(slot)->pages = 0; // no pages yet
	process_at(slot)->ptab = 0; // no page tables yet
	process_at(slot)->kernel = kernel;
	process_at(slot)->page_directory = paging_create_dir();
	process_at(slot)->lock = initial_lock;
	process_at(slot)->ipc_queue.first = process_at(slot)->ipc_queue.last = NULL;
	process_at(slot)->vmc_page = phys_alloc();
	{ // setup the virtual memory for vus_alloc([size]) to work
		u32 *temp = virt_valloc(4096);
		paging_map((pointer)temp,process_at(slot)->vmc_page,WRITABLE | PRESENT);
		for(i = 0;i < 32;i++){
			temp[i] = 0xFFFFFFFF;
		}
		for(; i < 1024; i++){
			temp[i] = 0;
		}
		temp[1021] = 0xFFFFFFFF;
		virt_free((pointer)temp);
	}
	debug_printf("created process: %i\npd = 0x%x\ndispatcher = NONE\n",slot,process_at(slot)->page_directory);
	release_lock(&system.p_lock);
	return process_at(slot);
}

cap_t *arch_thread_create(process_t *p, pointer start, pointer stack, bool real_thread){
	unsigned int i = 0;
	if(p == NULL){
		return NULL;
	}
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&p->lock)) ;
	release_lock(&system.p_lock);
	debug_printf("expanding p->thread\n");
	thread_t **temp = p->thread;
	p->thread = virt_malloc(sizeof(thread_t *) * (p->rtc + 1));
	if (temp) {
		for(i = 0; i < p->rtc; i++){ // copy the old threads into the new list
			p->thread[i] = temp[i];
		}
		virt_free((pointer)temp);
	}
	thread_t *t = p->thread[p->rtc] = virt_malloc(sizeof(thread_t));
	p->rtc++;
	t->empty = false;
	t->paused = false;
	t->parked = false;
	t->again = false;
	t->queue = NULL;
	t->next = t->prev = NULL;
	t->process = p;
	t->times_scheduled = 0; // not yet run
	t->data = 0;
	t->user_stack = stack;
	t->fpu_data = NULL; // hasn't used the fpu yet
	t->lock = initial_lock;
	debug_printf("new thread is at 0x%x (%i)\n",(pointer)t,(p->rtc-1));

	if(p->kernel){
#define r(X) ((task_stack_t *)(t->user_stack - sizeof(task_stack_t)))->X
		r(cs) = 0x08;
		r(ds) = 0x10;
		r(es) = 0x10;
		r(fs) = 0x10;
		r(gs) = 0x10;
		r(ss) = 0x10;
		r(eip) = start;
		r(esp) = stack;
#undef r
	t->user_stack = t->user_stack - sizeof(task_stack_t) + 4;
	}else if (real_thread) {
#define r(X) t->kernel_stack.X
		r(cs) = 0x1b;
		r(ds) = 0x23;
		r(es) = 0x23;
		r(fs) = 0x23;
		r(gs) = 0x23;
		r(eflags) = 0x3202;
		r(ss) = 0x23;
		r(eip) = start;
		r(esp) = stack;
#undef r
	}
	pointer t_t = (pointer)running_thread();
	running_thread() = t;
	cap_t *c = cap_create(thread_cap_t);
	c->info.thread = t;
	t->id = c->id;
	atomic_inc(&c->k_ref_count);
	running_thread() = (thread_t *)t_t;
	release_lock(&p->lock);
	if(real_thread){
		enqueue_thread(t);
	}
	debug_printf("thread(0x%x, 0x%x, %s)\n",start,stack,(real_thread) ? "true" : "false");
	return c;
}

void arch_thread_delete(thread_t *t){
	process_t *p = t->process;
	size_t i = 0;
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&p->lock)) ;
	release_lock(&system.p_lock);
	cap_delete_thread(p, t);
	while(i < p->rtc && p->thread[i] != t) i++;
	if(i < p->rtc){ // take it out of the list
		p->rtc--;
		for(; i < p->rtc; i++){
			p->thread[i] = p->thread[i + 1];
		}
	}
	release_lock(&p->lock);
	if(t->fpu_data != NULL){
		virt_free((pointer)t->fpu_data);
	}
	virt_free((pointer)t);
}

static void idle(void){
	while(1){
		__asm__ volatile("sti; hlt");
	}
}

void arch_idle(void){
	// (nothing on it is needed once it's interrupted by something to do)
	static struct { u32 space[1024]; task_stack_t start; } idle_stack;
	task_stack_t *s = &idle_stack.start;
	s->cs = 0x08;
	s->ds = s->es = s->fs = s->gs = 0x10;
	s->ebp = 0; // (the end of a debug_backtrace)
	s->eflags = 0x202;
	s->eip = (pointer)idle;
	curr_stack = s;
}
