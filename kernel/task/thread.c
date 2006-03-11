//              ---- thread.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

cap_id thread_create( pointer start , pointer stack ){
	return arch_thread_create(running_proc(), start, stack , true)->id;
}

bool process_thread_create( cap_id cap , pointer start , pointer stack ){
	// if(cap == local){
	//	arch_thread_create(cap.info.process , start , stack , true )
	// } else {
	//	send this message to the correct network system
	// }
	print("process_thread_create: NOT IMPLEMENTED\n");
	return false;
}

bool thread_pause( cap_id cap ){
	/* struct cap *c = &running_proc()->caps->table[cap.split.index];
	if(c->kernel.type != thread_cap_t || c->id.split.version != cap.split.version){
		print("CAP IS WRONG TYPE or VERSION\n");
		release_lock(&system.p_lock);
		release_lock(&running_proc()->lock);
		return false; // bastard, this isnt a valid cap for this op
	}*/
	//running_proc()->caps->table[cap.split.index].info.thread->paused = true;
	// also need to unschedule it
	print("thread_pause: NOT FINISHED, THREAD NOT ACTUALLY PAUSED\n");
	return true;
}

bool thread_resume( cap_id cap ){
	//struct cap *c = &running_proc()->caps->table[cap.split.index];
	/*if(c->kernel.type != thread_cap_t || c->id.split.version != cap.split.version){
		print("CAP IS WRONG TYPE or VERSION\n");
		release_lock(&system.p_lock);
		release_lock(&running_proc()->lock);
		return false; // bastard, this isnt a valid cap for this op
	}*/
	//running_proc()->caps->table[cap.split.index].info.thread->paused = false;
	// also need to re-schedule it
	print("thread_resume: NOT FINISHED, THREAD NOT ACTUALLY RESUMED\n");
	return false;
}

bool thread_sleep( pointer msec ){
	print("thread_sleep: NOT IMPLEMENTED\n");
	return false;
}

void thread_delete_self(void){
	print("thread_delete_self: NOT IMPLEMENTED\n");
}

bool thread_delete( cap_id cap ){
	print("thread_delete: NOT IMPLEMENTED\n");
	return false;
}

bool yield(void){
	print("yield: NOT IMPLEMENETED\n");
	return false;
}

