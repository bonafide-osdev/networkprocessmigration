//              ---- ipc.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

ipc_cap_object_t *ipc_object_create( cap_id caps[2] , process_t *proc[2] ){
	ipc_cap_object_t *ico = virt_malloc(sizeof(ipc_cap_object_t));
	if(ico == NULL){
		return NULL;
	}
	ico->dual_object = false; // (there's no network yet)
	ico->lock = initial_lock;
	for(int i = 0; i < 2; i++){
		ico->buffer[i] = virt_malloc(IPC_SIZE);
		ico->buff_size[i] = 0; // nothing is used yet
		ico->buff_msize[i] = IPC_SIZE;
		ico->proc[i] = proc[i];
		ico->thread[i] = NULL;
		ico->cap[i] = caps[i];
	}
	if(ico->buffer[0] == NULL || ico->buffer[1] == NULL){
		for(int i = 0; i < 2; i++){
			if(ico->buffer[i] != NULL){
				virt_free((pointer)ico->buffer[i]);
			}
		}
		virt_free((pointer)ico);
		return NULL;
	}
	return ico;
}

int ipc_object_end( ipc_cap_object_t *ico , process_t *p , cap_id cap ){
	for(int i = 0; i < 2; i++){
		// (the ids alone can be the same, in two processes)
		if(ico->proc[i] == p && ico->cap[i].id == cap.id){
			return i;
		}
	}
	return -1;
}

// (with system.p_lock)
void ipc_object_close( ipc_cap_object_t *ico , int side ){
	while(grab_lock(&ico->lock)) ;
	ico->proc[side] = NULL;
	ico->thread[side] = NULL;
	ico->buff_size[side] = 0; // (what it sent can still be received)
	if(ico->proc[!side] == NULL){
		virt_free((pointer)ico->buffer[0]);
		virt_free((pointer)ico->buffer[1]);
		virt_free((pointer)ico);
		return;
	}
	release_lock(&ico->lock);
}

// The object of one of our IPC caps, locked, and which end we are. NULL if it
// isn't a cap for this
static ipc_cap_object_t *ipc_grab_object(cap_id cap, int *me){
	process_t *p = running_proc();
	ipc_cap_object_t *ico = NULL;
	while(grab_lock(&system.p_lock)) ;
	if(cap.split.index < p->caps->size){
		cap_t *c = &p->caps->table[cap.split.index];
		if(c->kernel.type == ipc_cap_t && c->id.id == cap.id){
			ico = c->info.ico;
			while(grab_lock(&ico->lock)) ;
			*me = ipc_object_end(ico, p, cap);
		}
	}
	release_lock(&system.p_lock);
	return ico;
}

bool ipc_reply(cap_id cap , pointer out, size_t sout){
	int me;
	bool ret = false;
	ipc_cap_object_t *ico = ipc_grab_object(cap, &me);
	if(ico == NULL){
		debug_printf("CAP IS WRONG TYPE or VERSION\n");
		return false; // this isnt a valid cap for this op
	}
	int other = !me;
	if(ico->proc[other] == NULL){
		debug_printf("OTHER END IS GONE\n");
	}else if(sout == 0 || sout > ico->buff_msize[other] - ico->buff_size[other]){
		debug_printf("OTHER END CANT HANDLE THIS\n"); // its not gonna fit
	}else{
		// after what's already waiting
		memcpy((u8 *)ico->buffer[other] + ico->buff_size[other], (void *)out, sout);
		ico->buff_size[other] += sout;
		ret = true;
	}
	release_lock(&ico->lock);
	return ret;
}

// The first of our caps that has something to receive, or 0
static cap_id ipc_find_data(void){
	process_t *p = running_proc();
	cap_id found = { 0 };
	while(grab_lock(&system.p_lock)) ;
	for(u32 i = 0; i < p->caps->size && found.id == 0; i++){
		cap_t *c = &p->caps->table[i];
		if(c->kernel.type == ipc_cap_t && c->info.ico->buff_size[ipc_object_end(c->info.ico, p, c->id)] > 0){
			found = c->id;
		}
	}
	release_lock(&system.p_lock);
	return found;
}

size_t ipc_recv(cap_id *c, pointer in, size_t sin, bool block){
	// (we are meant to wait here if block is set and there is nothing yet)
	size_t len = 0;
	int me;
	cap_id cap = *c;
	if(cap.id == 0){ // lets look for ANY data we can recv
		cap = ipc_find_data();
	}
	ipc_cap_object_t *ico = ipc_grab_object(cap, &me);
	if(ico != NULL){
		u8 *data = ico->buffer[me];
		len = (sin > ico->buff_size[me]) ? ico->buff_size[me] : sin;
		if(len > 0){
			memcpy((void *)in, data, len);
			ico->buff_size[me] -= len;
			for(size_t i = 0; i < ico->buff_size[me]; i++){ // move the rest to the front
				data[i] = data[i + len];
			}
		}
		release_lock(&ico->lock);
	}
	if(len == 0){
		switch_threads = true; // let someone else run, who might send something
	}else{
		*c = cap;
	}
	return len;
}

// Send a message, and get the answer in its place
size_t ipc_send( cap_id cap , pointer message , size_t size ){
	if(!ipc_reply(cap, message, size)){
		return 0;
	}
	return ipc_recv(&cap, message, size, true);
}
