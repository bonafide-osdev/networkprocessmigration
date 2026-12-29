//              ---- process.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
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

static void finish(process_t *p){
	if(!p->finished){
		p->finished = true;
		p->next_finished = system.finished;
		system.finished = p;
	}
}

void process_use( process_t *p ){
	p->users++;
}

void process_unuse( process_t *p ){
	if(--p->users == 0){
		finish(p);
	}
}

bool process_keep( process_t *p , pointer address , pointer start , size_t size ){
	device_memory *d = virt_malloc(sizeof(device_memory));
	if(d == NULL){
		return false;
	}
	*d = (device_memory){ p->device_memory, address, start, size };
	p->device_memory = d;
	return true;
}

static void free_first( device_memory **from ){
	device_memory *d = *from;
	*from = d->next;
	for(size_t i = 0; i < d->size; i += PAGE_SIZE){
		phys_free(d->start + i);
	}
	virt_free((pointer)d);
}

void process_unkeep( process_t *p , pointer address , size_t size ){
	for(device_memory **d = &p->device_memory; *d != NULL; d = &(*d)->next){
		if((*d)->address == address && (*d)->size == size){
			free_first(d);
			return;
		}
	}
}

void process_unkeep_all( process_t *p ){
	while(p->device_memory != NULL){
		free_first(&p->device_memory);
	}
}

void process_end( process_t *p ){
	p->dead = true;
	finish(p);
}

void process_kill( process_t *p ){
	process_use(p); // (it can't be deleted until this is done with it)
	bool ours = false;
	size_t i = 0;
	while(i < p->rtc){
		thread_t *t = p->thread[i];
		if(t == running_thread()){
			ours = true;
			i++;
		}else{
			dequeue_thread(t);
			arch_thread_delete(t); // (which takes it out of the list)
		}
	}
	if(ours){
		thread_delete_self();
	}
	process_unuse(p);
}

// Let a process do some of what this one can (so whoever makes one decides, and nobody can get more than they have). It
// can't have started yet: a thread keeps what it's made with. Nor can it be on another machine
bool process_allow( cap_id cap , pointer rights ){
	if(cap_far_process(cap) != NULL || (rights & ~running_proc()->rights) != 0){
		return false;
	}
	process_t *p = running_proc()->caps->table[cap.split.index].info.process;
	if(p->rtc != 0){
		return false;
	}
	p->rights |= rights;
	if(rights & right_hardware){
		p->tied |= tied_ports; // (its threads can use them without asking)
	}
	return true;
}

bool process_destroy( cap_id cap ){
	if(cap_far_process(cap) != NULL){
		net_process_kill(cap);
		return true;
	}
	process_kill(running_proc()->caps->table[cap.split.index].info.process);
	return true;
}

void process_end_all( net_id home ){
	for(u32 i = 0; i < system.process_count; i++){
		process_t *p = process_at(i);
		if(p->home != BADHOST && (home == ALLHOST || p->home == home)){
			p->orphan = system.orphans = true;
			switch_threads = true; // (process_collect does it)
		}
	}
}

void process_collect(void){
	process_move_now();
	while(system.orphans){
		system.orphans = false;
		for(u32 i = 0; i < system.process_count; i++){
			process_t *p = process_at(i);
			if(p->orphan && p->rtc > 0){ // (or it's ending anyway)
				debug_printf("PROCESS: '%s' is ended, as the machine that it was for is gone\n", p->description);
				if(running_thread() != NULL && running_thread()->process == p){
					running_thread() = NULL; // (it's in the queue now, like the others)
				}
				process_kill(p);
			}
			p->orphan = false;
		}
	}
	while(system.finished != NULL){
		process_t *p = system.finished;
		system.finished = p->next_finished;
		process_move_ended(p);
		p->dead = true; // (it might never have had a thread)
		// (whatever was talking to it finds out. This can finish other processes, and
		// be the last use of this one, which is still marked)
		cap_delete_all(p);
		io_release_all(p);
		paging_empty_dir(p->page_directory);
		if(p->users == 0){
			debug_printf("Destroyed process '%s' (%i pages are free)\n", p->description, phys_unused());
			arch_process_delete(p);
		}else{
			p->finished = false; // (it's deleted when they've gone)
			if(!p->ended){
				ipc_process_ended(p);
			}
		}
	}
}

// Which machine is this the name of ? (BADHOST: it isn't one)
static net_id find_host( const char *name , size_t size ){
	net_id host = 0;
	size_t i;
	for(i = 0; i < size && name[i] != '\0'; i++){
		const char c = name[i];
		if(i == 8 || !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))){
			return BADHOST;
		}
		host = host * 16 + ((c <= '9') ? c - '0' : c - 'a' + 10);
	}
	return host;
}

cap_id process_create( bool force_local , pointer machine_type , size_t mt_size , bool again ){
	// first we need to determine if there is someone else who will take this process
	net_id bhost = BADHOST;
	if(!force_local && (bhost = find_host((const char *)machine_type, mt_size)) == BADHOST){
		bhost = better_host();
	}
	if(bhost != BADHOST){
		// ok bhost is better to run a new process on
		// so we will send it there
		return net_process_create(bhost, again);
	}else{
		// either localhost was forced, or we are the best host to start on
		process_t *p = arch_process_create(false);
		cap_t *c = (p == NULL) ? NULL : cap_create(process_cap_t);
		if(c == NULL){
			if(p != NULL){
				arch_process_delete(p);
			}
			return (cap_id){ 0 };
		}
		p->home = running_proc()->home; // (if it has to end, so does what it started)
		c->info.process = p;
		process_use(p);
		return c->id;
	}
}

// Share pages of this process's with another one. It can't write to them: it
// gets its own copy of a page if it tries
bool process_map( cap_id cap , pointer start , pointer lstart , size_t size , bool read_only , bool again ){
	if(start % PAGE_SIZE || lstart % PAGE_SIZE){
		return false;
	}
	if(cap_far_process(cap) != NULL){
		return net_process_map(cap, start, lstart, size, read_only, again);
	}
	process_t *me = running_proc();
	process_t *to = me->caps->table[cap.split.index].info.process;
	if(to->frozen){
		return net_wait();
	}
	vus_falloc(to, start, size);
	// (paging_map works on the running process)
	bool ok = true;
	for(pointer i = 0; i < size && ok; i += PAGE_SIZE){
		(void)*(volatile char *)(lstart + i); // (page it in)
		pointer page = paging_phys_addr(lstart + i);
		running_proc() = to;
		ok = paging_map(start + i , page , USER_MODE | PRESENT);
		running_proc() = me;
	}
	return ok;
}

bool page_is_empty(const void *page){
	const u32 *data = page;
	size_t i = 0;
	while(i < PAGE_SIZE / sizeof(u32) && data[i] == 0){
		i++;
	}
	return i == PAGE_SIZE / sizeof(u32);
}

bool process_give_page(process_t *p, pointer start, const void *data, bool read_only){
	process_t *me = running_proc();
	void *copy = virt_valloc(PAGE_SIZE);
	if(copy == NULL){
		return false;
	}
	memcpy(copy, data, PAGE_SIZE);
	const pointer page = paging_phys_addr((pointer)copy);
	running_proc() = p; // (paging_map works on the running process)
	const bool ok = paging_map(start, page, USER_MODE | PRESENT | (read_only ? 0 : WRITABLE));
	running_proc() = me;
	virt_free((pointer)copy); // (the process has it now)
	return ok;
}

void process_take_page(process_t *p, pointer start){
	const pointer cr3 = read_cr3();
	write_cr3(p->page_directory);
	paging_unmap(start);
	write_cr3(cr3);
}
