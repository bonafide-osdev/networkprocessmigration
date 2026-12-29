//              ---- io_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// (these are with system.p_lock)

// Does any process have some of these ?
static bool ports_used(pointer start, size_t size){
	for(u32 i = 0; i < system.process_count; i++){
		for(const io_range_t *r = process_at(i)->ports; r != NULL; r = r->next){
			if(start < r->start + r->size && r->start < start + size){
				return true;
			}
		}
	}
	return false;
}

// false: something has some of them already
bool io_grab_ports( pointer start , size_t size ){
	if(size == 0 || start >= IO_PORTS || size > IO_PORTS - start){
		return false;
	}
	io_range_t *r = virt_malloc(sizeof(io_range_t));
	if(r == NULL){
		return false;
	}
	while(grab_lock(&system.p_lock)) ;
	bool unused = !ports_used(start, size);
	if(unused){
		r->start = start;
		r->size = size;
		r->next = running_proc()->ports;
		running_proc()->ports = r;
		running_proc()->tied |= tied_ports;
	}
	release_lock(&system.p_lock);
	if(!unused){
		virt_free((pointer)r);
	}
	return unused;
}

// (all of what it grabbed at once)
bool io_release_ports( pointer start , size_t size ){
	while(grab_lock(&system.p_lock)) ;
	io_range_t **at = &running_proc()->ports;
	while(*at != NULL && !((*at)->start == start && (*at)->size == size)){
		at = &(*at)->next;
	}
	io_range_t *r = *at;
	if(r != NULL){
		*at = r->next;
	}
	release_lock(&system.p_lock);
	if(r == NULL){
		return false;
	}
	virt_free((pointer)r);
	return true;
}

void io_release_all(process_t *p){
	while(p->ports != NULL){
		io_range_t *r = p->ports;
		p->ports = r->next;
		virt_free((pointer)r);
	}
}
