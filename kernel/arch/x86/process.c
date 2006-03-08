//              ---- process.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

void thread_load(struct thread *t){
	if(t == NULL){ // nothing else to run: carry on with what was interrupted
		return;
	}
	if(t->process->page_directory != (u32)read_cr3()){
		write_cr3((void *)t->process->page_directory);
	}
	tsspoint->esp0 = (pointer)(&t->kernel_stack.end);
	if(t->process->kernel){
		curr_stack = (struct task_stack *)((u32)t->user_stack - 4);
	}else{
		curr_stack = (struct task_stack *)((u32)&t->kernel_stack);
	}
}

struct process *arch_process_create(bool kernel){
	int i;
	int slot;
	while(grab_lock(&system.p_lock)) ;
	slot = system.process_count;
	// make room for it in the list
	struct process **old_list = system.process, **new_list = malloc(sizeof(struct process *) * (slot + 1));
	for(i = 0; i < slot; i++){
		new_list[i] = old_list[i];
	}
	system.process = new_list;
	if(old_list != NULL){
		free((pointer)old_list);
	}
	system.process_count++;
	process_at(slot) = malloc(sizeof(struct process));
	process_at(slot)->thread = NULL; // no threads
	process_at(slot)->priority = finished_soon; // default
	process_at(slot)->caps = create_captable(); // setup a cap_table (a page of them)
	process_at(slot)->rtc = 0; // no threads yet
	process_at(slot)->page_faults = 0; // no page faults yet
	process_at(slot)->pages = 0; // no pages yet
	process_at(slot)->ptab = 0; // no page tables yet
	process_at(slot)->kernel = kernel;
	process_at(slot)->page_directory = create_pd();
	process_at(slot)->lock = initial_lock;
	process_at(slot)->vmc_page = palloc();
	{ // setup the virtual memory for vus_alloc([size]) to work
		u32 *temp = valloc(4096);
		map_page((pointer)temp,process_at(slot)->vmc_page,WRITABLE | PRESENT);
		for(i = 0;i < 32;i++){
			temp[i] = 0xFFFFFFFF;
		}
		for(; i < 1024; i++){
			temp[i] = 0;
		}
		temp[1021] = 0xFFFFFFFF;
		free((pointer)temp);
	}
	print("created process: %i\npd = 0x%lx\ndispatcher = NONE\n",slot,process_at(slot)->page_directory);
	release_lock(&system.p_lock);
	return process_at(slot);
}

struct cap *arch_thread_create(struct process *p, pointer start, pointer stack, bool real_thread){
	unsigned int i = 0;
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&p->lock)) ;
	release_lock(&system.p_lock);
	print("expanding p->thread\n");
	struct thread **temp = p->thread;
	p->thread = malloc(sizeof(struct thread *) * (p->rtc + 1));
	if (temp) {
		for(i = 0; i < p->rtc; i++){ // copy the old threads into the new list
			p->thread[i] = temp[i];
		}
		free((pointer)temp);
	}
	struct thread *t = p->thread[p->rtc] = malloc(sizeof(struct thread));
	p->rtc++;
	t->empty = false;
	t->process = p;
	t->times_scheduled = 0; // not yet run
	t->user_stack = stack;
	t->lock = initial_lock;
	print("new thread is at 0x%lx (%li)\n",(pointer)t,(p->rtc-1));

	if(p->kernel){
#define r(X) ((struct task_stack *)(t->user_stack - sizeof(struct task_stack)))->X
		r(cs) = 0x08;
		r(ds) = 0x10;
		r(es) = 0x10;
		r(fs) = 0x10;
		r(gs) = 0x10;
		r(ss) = 0x10;
		r(eip) = start;
		r(esp) = stack;
#undef r
	t->user_stack = t->user_stack - sizeof(struct task_stack) + 4;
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
	struct cap *c = create_cap(thread_cap_t);
	c->info.thread = t;
	atomic_inc(&c->k_ref_count);
	running_thread() = (struct thread *)t_t;
	release_lock(&p->lock);
	if(real_thread){
		enqueue_thread(t, p->priority);
	}
	print("thread(0x%lx, 0x%lx, %s)\n",start,stack,(real_thread) ? "true" : "false");
	return c;
}
