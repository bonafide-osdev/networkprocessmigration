//              ---- thread.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

cap_id thread_create( pointer start , pointer stack ){
	print("thread_create: NOT IMPLEMENTED\n");
	return (cap_id){ 0 };
}

bool process_thread_create( cap_id cap , pointer start , pointer stack ){
	print("process_thread_create: NOT IMPLEMENTED\n");
	return false;
}

bool thread_pause( cap_id cap ){
	print("thread_pause: NOT IMPLEMENTED\n");
	return false;
}

bool thread_resume( cap_id cap ){
	print("thread_resume: NOT IMPLEMENTED\n");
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

