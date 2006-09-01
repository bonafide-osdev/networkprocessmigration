//              ---- thread.c ----
// this source code (making up part the NPM kernel)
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

bool thread_pause( cap_id cap ){
	/* cap_t *c = &running_proc()->caps->table[cap.split.index];
	if(c->kernel.type != thread_cap_t || c->id.split.version != cap.split.version){
		debug_printf("CAP IS WRONG TYPE or VERSION\n");
		release_lock(&system.p_lock);
		release_lock(&running_proc()->lock);
		return false; // bastard, this isnt a valid cap for this op
	}*/
	//running_proc()->caps->table[cap.split.index].info.thread->paused = true;
	// also need to unschedule it
	debug_printf("thread_pause: NOT FINISHED, THREAD NOT ACTUALLY PAUSED (0x%lx)\n", cap.id);
	return true;
}

bool thread_resume( cap_id cap ){
	//cap_t *c = &running_proc()->caps->table[cap.split.index];
	/*if(c->kernel.type != thread_cap_t || c->id.split.version != cap.split.version){
		debug_printf("CAP IS WRONG TYPE or VERSION\n");
		release_lock(&system.p_lock);
		release_lock(&running_proc()->lock);
		return false; // bastard, this isnt a valid cap for this op
	}*/
	//running_proc()->caps->table[cap.split.index].info.thread->paused = false;
	// also need to re-schedule it
	debug_printf("thread_resume: NOT FINISHED, THREAD NOT ACTUALLY RESUMED (0x%lx)\n", cap.id);
	return false;
}

bool thread_sleep( pointer msec ){
	debug_printf("thread_sleep: NOT IMPLEMENTED (%li)\n", msec);
	return false;
}

void thread_delete_self(void){
	thread_t *t = running_thread();
	debug_printf("thread_delete_self: 0x%lx\n", (pointer)t);
	arch_thread_delete(t);
	running_thread() = NULL;
	arch_idle(); // (unless there's another thread to switch to)
	switch_threads = true;
}

bool thread_delete( cap_id cap ){
	debug_printf("thread_delete: NOT IMPLEMENTED (0x%lx still exists)\n", cap.id);
	return false;
}

bool yield(void){
	switch_threads = true;
	return true;
}

