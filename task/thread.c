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
	running_proc()->caps->table[cap.split.index].info.thread->paused = true;
	// also need to unschedule it
	debug_printf("thread_pause: NOT FINISHED, THREAD NOT ACTUALLY PAUSED (0x%x)\n", cap.id);
	return true;
}

bool thread_resume( cap_id cap ){
	running_proc()->caps->table[cap.split.index].info.thread->paused = false;
	// also need to re-schedule it
	debug_printf("thread_resume: NOT FINISHED, THREAD NOT ACTUALLY RESUMED (0x%x)\n", cap.id);
	return false;
}

bool thread_sleep( pointer msec ){
	running_thread()->sleep_till = get_time() + msec / 10; // (it's in 1/100ths of a second)
	debug_printf("thread_sleep: NOT IMPLEMENTED (%i)\n", msec);
	return false;
}

void thread_delete_self(void){
	thread_t *t = running_thread();
	debug_printf("thread_delete_self: 0x%x\n", (pointer)t);
	arch_thread_delete(t);
	running_thread() = NULL;
	arch_idle(); // (unless there's another thread to switch to)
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

