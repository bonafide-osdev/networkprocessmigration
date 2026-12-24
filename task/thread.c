//              ---- thread.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

cap_id thread_create( pointer start , pointer stack ){
	switch_threads = true;
	return arch_thread_create(running_proc(), start, stack , true)->id;
}

bool process_thread_create( cap_id cap , pointer start , pointer stack ){
	// if(cap == local){
		process_t *p = running_proc()->caps->table[cap.split.index].info.process;
		return arch_thread_create(p , start , stack , true ) != NULL;
	// } else {
	//	send this message to the correct network system
	// }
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
	debug_printf("thread_delete_self: 0x%x\n", (pointer)t);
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
	debug_printf("thread_delete: 0x%x\n", (pointer)t);
	dequeue_thread(t);
	arch_thread_delete(t);
	return true;
}

bool yield(void){
	switch_threads = true;
	return true;
}

