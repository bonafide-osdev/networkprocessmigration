//              ---- process.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

void set_description( process_t *p , const char *description ){
	size_t i;
	for(i = 0; i < PROCESS_DESCRIPTION_LENGTH && description[i] != '\0'; i++){
		p->description[i] = description[i];
	}
	p->description[i] = '\0';
}

cap_id process_create( bool force_local , pointer machine_type , size_t mt_size ){
	// first we need to determine if there is someone else who will take this process
	net_id bhost = BADHOST;
	if(!force_local && (bhost = better_host()) != BADHOST){
		// ok bhost is better to run a new process on
		// so we will send it there
		debug_printf("process_create: network start NOT IMPLEMENTED\n");
		return (cap_id){ 0 };
	}else{
		// either localhost was forced, or we are the best host to start on
		process_t *p = arch_process_create(false);
		cap_t *c = cap_create(process_cap_t);
		if(c == NULL){
			return (cap_id){ 0 };
		}
		c->info.process = p;
		return (cap_id){ c->id.id };
	}
}

// Share pages of this process's with another one. It can't write to them: it
// gets its own copy of a page if it tries
bool process_map( cap_id cap , pointer start , pointer lstart , size_t size ){
	if(start % PAGE_SIZE || lstart % PAGE_SIZE){
		return false;
	}
	process_t *me = running_proc();
	process_t *to = me->caps->table[cap.split.index].info.process;
	// (paging_map and vus_falloc work on the running process)
	running_proc() = to;
	vus_falloc(start, size);
	running_proc() = me;
	for(pointer i = 0; i < size; i += PAGE_SIZE){
		(void)*(volatile char *)(lstart + i); // (page it in)
		pointer page = paging_phys_addr(lstart + i);
		running_proc() = to;
		paging_map(start + i , page , USER_MODE | PRESENT);
		running_proc() = me;
	}
	return true;
}
