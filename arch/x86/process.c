//              ---- process.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

#define EFLAGS_PORTS 0x3000 // it can use the I/O ports (and turn interrupts off)
#include "int/local.h"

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

// (with nothing in it that's been allocated, if that's not all of it)
static void free_process(process_t *p){
	if(p->caps != NULL){
		cap_free_table(p->caps);
	}
	if(p->page_directory != 0){
		paging_free_dir(p->page_directory);
	}
	process_unkeep_all(p); // (nothing looks after a device for it now)
	if(p->vmc_map != NULL){
		virt_free((pointer)p->vmc_map);
	}
	virt_free((pointer)p);
}

process_t *arch_process_create(bool kernel){
	u32 i;
	process_t *p = virt_malloc(sizeof(process_t));
	if(p == NULL){
		return NULL;
	}
	memset(p, 0, sizeof(process_t)); // no threads, ports, page faults or pages yet
	p->priority = finished_soon; // default
	set_description(p, "a program"); // (until it says)
	p->kernel = kernel;
	p->lock = initial_lock;
	p->caps = cap_create_table(); // setup a cap_table (a page of them)
	p->page_directory = paging_create_dir();
	p->vmc_lock = initial_lock;
	if(!vus_create_map(p) || p->caps == NULL || p->page_directory == 0){
		free_process(p);
		return NULL;
	}

	// make room for it in the list
	while(grab_lock(&system.p_lock)) ;
	process_t **old_list = system.process, **new_list = virt_malloc(sizeof(process_t *) * (system.process_count + 1));
	if(new_list != NULL){
		for(i = 0; i < system.process_count; i++){
			new_list[i] = old_list[i];
		}
		new_list[i] = p;
		system.process = new_list;
		system.process_count++;
		if(old_list != NULL){
			virt_free((pointer)old_list);
		}
	}
	release_lock(&system.p_lock);
	if(new_list == NULL){
		free_process(p);
		return NULL;
	}
	debug_printf("created process: %i\npd = 0x%x\n", system.process_count - 1, p->page_directory);
	return p;
}

void arch_process_delete(process_t *p){
	u32 i = 0;
	while(grab_lock(&system.p_lock)) ;
	while(i < system.process_count && process_at(i) != p) i++;
	if(i < system.process_count){ // take it out of the list
		system.process_count--;
		for(; i < system.process_count; i++){
			process_at(i) = process_at(i + 1);
		}
	}
	release_lock(&system.p_lock);
	free_process(p);
}

// Put a thread in its process's list. (list is new, and has room for it)
static void add_thread(process_t *p, thread_t *t, thread_t **list){
	while(grab_lock(&p->lock)) ;
	size_t i;
	for(i = 0; i < p->rtc; i++){ // copy the old threads into the new list
		list[i] = p->thread[i];
	}
	list[i] = t;
	if(p->thread != NULL){
		virt_free((pointer)p->thread);
	}
	p->thread = list;
	p->rtc++;
	release_lock(&p->lock);
	process_use(p);
}

// (NULL: there's no memory, or the process has ended)
cap_t *arch_thread_create(process_t *p, pointer start, pointer stack){
	if(p == NULL || p->dead){
		return NULL;
	}
	thread_t *t = virt_malloc(sizeof(thread_t));
	thread_t **list = virt_malloc(sizeof(thread_t *) * (p->rtc + 1));
	cap_t *c = (t == NULL || list == NULL) ? NULL : cap_create_p(p, thread_cap_t);
	if(c == NULL){
		if(t != NULL){
			virt_free((pointer)t);
		}
		if(list != NULL){
			virt_free((pointer)list);
		}
		return NULL;
	}
	memset(t, 0, sizeof(thread_t)); // not yet run, isn't on any queue, and hasn't used the fpu yet
	t->process = p;
	t->user_stack = stack;
	t->lock = initial_lock;
	t->id = c->id;
	c->info.thread = t;
	atomic_inc(&c->k_ref_count);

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
	}else{
#define r(X) t->kernel_stack.X
		r(cs) = 0x1b;
		r(ds) = 0x23;
		r(es) = 0x23;
		r(fs) = 0x23;
		r(gs) = 0x23;
		r(eflags) = 0x202 | ((p->rights & right_hardware) ? EFLAGS_PORTS : 0);
		r(ss) = 0x23;
		r(eip) = start;
		r(esp) = stack;
#undef r
	}

	add_thread(p, t, list);
	enqueue_thread(t);
	return c;
}

void arch_thread_save(const thread_t *t, thread_saved_t *to){
	to->registers = t->kernel_stack;
	to->has_fpu = (t->fpu_data != NULL);
	if(to->has_fpu){
		fpu_copy(t, &to->fpu);
	}
}

thread_t *arch_thread_load(process_t *p, const thread_saved_t *from){
	thread_t *t = virt_malloc(sizeof(thread_t));
	thread_t **list = virt_malloc(sizeof(thread_t *) * (p->rtc + 1));
	if(t != NULL){
		memset(t, 0, sizeof(thread_t));
	}
	if(t == NULL || list == NULL || (from->has_fpu && !fpu_give(t, &from->fpu))){
		if(t != NULL){
			virt_free((pointer)t);
		}
		if(list != NULL){
			virt_free((pointer)list);
		}
		return NULL;
	}
	t->process = p;
	t->lock = initial_lock;
	t->kernel_stack = from->registers;
	t->kernel_stack.eflags &= ~EFLAGS_PORTS; // (nothing that moves has that right)
	t->user_stack = from->registers.esp; // (only the kernel's own use this)
	add_thread(p, t, list);
	return t;
}

void arch_thread_delete(thread_t *t){
	process_t *p = t->process;
	size_t i = 0;
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&p->lock)) ;
	release_lock(&system.p_lock);
	process_move_forget(t);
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
	if(p->rtc == 0){
		virt_free((pointer)p->thread);
		p->thread = NULL;
		process_end(p);
	}
	process_unuse(p);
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
