//              ---- thread.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

cap_id thread_create( pointer start , pointer stack ){
	switch_threads = true;
	cap_t *c = arch_thread_create(running_proc(), start, stack);
	return (c == NULL) ? (cap_id){ 0 } : c->id;
}

bool process_thread_create( cap_id cap , pointer start , pointer stack , bool again ){
	if(cap_far_process(cap) != NULL){
		return net_process_start(cap, start, stack, again);
	}
	process_t *p = running_proc()->caps->table[cap.split.index].info.process;
	if(p->frozen){
		return net_wait();
	}
	return arch_thread_create(p , start , stack ) != NULL;
}

// (syscalls.c checks the caps these get)
bool thread_pause( cap_id cap ){
	pause_thread(running_proc()->caps->table[cap.split.index].info.thread);
	return true;
}

bool thread_resume( cap_id cap ){
	resume_thread(running_proc()->caps->table[cap.split.index].info.thread);
	return true;
}

bool thread_sleep( pointer msec ){
	sleep_until(get_time() + msec / 10 + (msec % 10 != 0)); // (it's in 1/100ths of a second)
	return true;
}

void thread_delete_self(void){
	thread_t *t = running_thread();
	arch_thread_delete(t);
	running_thread() = NULL;
	switch_threads = true;
}

bool thread_delete( cap_id cap ){
	thread_t *t = running_proc()->caps->table[cap.split.index].info.thread;
	if(t == running_thread()){
		thread_delete_self();
		return true;
	}
	dequeue_thread(t);
	arch_thread_delete(t);
	return true;
}

bool yield(void){
	switch_threads = true;
	return true;
}

