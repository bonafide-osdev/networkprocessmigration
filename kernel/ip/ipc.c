//              ---- ipc.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

// Put data in the buffer at the other end of c (both ends are locked)
static size_t ipc_put(struct cap *c, pointer out, size_t sout){
	struct ipc_buffer *buff = &c->info.ipc.p->caps->table[c->info.ipc.cid.split.index].info.ipc.buff;
	if(sout == 0 || sout > buff->msize || buff->size > buff->msize - sout){
		print("OTHER END CANT HANDLE THIS\n");
		return 0; // its not gonna fit
	}
	pointer *data = malloc(buff->size + sout);
	if(data == NULL){
		print("NO MEMORY FOR THIS\n");
		return 0;
	}
	if(buff->size > 0){ // keep what's already waiting
		memcpy(data, buff->data, buff->size);
		free((pointer)buff->data);
	}
	memcpy((void *)((pointer)data + buff->size), (void *)out, sout);
	buff->data = data;
	buff->size += sout;
	print("SUCCESS\n");
	return sout;
}

bool ipc_reply(cap_id cap , pointer out, size_t sout){
	struct process *us = running_proc();
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&us->lock)) ;
	struct cap *c = &us->caps->table[cap.split.index];
	if(cap.split.index >= us->caps->size || c->kernel.type != ipc_cap_t || c->id.split.version != cap.split.version){
		print("CAP IS WRONG TYPE or VERSION\n");
		release_lock(&us->lock);
		release_lock(&system.p_lock);
		return 0; // this isnt a valid cap for this op
	}
	struct process *them = c->info.ipc.p;
	if(them != us){
		while(grab_lock(&them->lock)) ;
	}
	release_lock(&system.p_lock);
	bool ret = (ipc_put(c, out, sout) != 0);
	if(them != us){
		release_lock(&them->lock);
	}
	release_lock(&us->lock);
	return ret;
}

// (our process is locked)
static size_t ipc_take(cap_id c, pointer in, size_t sin){
	struct cap_table *caps = running_proc()->caps;
	struct cap *cap;
	u32 i;
	if(c.id == 0){
		// lets look for ANY data we can recv
		i = 0;
		while(i < caps->size && (caps->table[i].kernel.type != ipc_cap_t || caps->table[i].info.ipc.buff.size == 0)){
			i++;
		}
		if(i >= caps->size){
			return 0;
		}
		cap = &caps->table[i];
	}else{
		if(c.split.index >= caps->size){
			return 0; // index too high
		}
		cap = &caps->table[c.split.index];
		if(cap->kernel.type != ipc_cap_t || cap->id.split.version != c.split.version){
			return 0; // this isnt a valid cap for this op
		}
		if(cap->info.ipc.buff.size == 0){
			return 0;
		}
	}
	// we have a winner
	struct ipc_buffer *buff = &cap->info.ipc.buff;
	size_t len = (sin > buff->size) ? buff->size : sin;
	memcpy((void *)in, buff->data, len);
	buff->size -= len;
	if(buff->size == 0){
		free((pointer)buff->data);
		buff->data = NULL;
	}else{ // move the rest to the front
		u8 *data = (u8 *)buff->data;
		for(i = 0; i < buff->size; i++){
			data[i] = data[i + len];
		}
	}
	return len;
}

size_t ipc_recv(cap_id c, pointer in, size_t sin, bool block){
	// (we are meant to wait here if block is set and there is nothing yet)
	while(grab_lock(&system.p_lock)) ;
	while(grab_lock(&running_proc()->lock)) ;
	release_lock(&system.p_lock);
	size_t len = ipc_take(c, in, sin);
	release_lock(&running_proc()->lock);
	return len;
}

size_t ipc_send( cap_id cap , pointer message , size_t size ){
	print("ipc_send: NOT IMPLEMENTED\n");
	return false;
}
