//              ---- ipmm.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// The memory is SHARE_SIZE bytes, whatever size it has to be, as the processes share
// a page table: so what either of them puts there, the other one has. It's at the same
// address in both. (These are with system.p_lock)
ipmm_cap_object_t *ipmm_object_create( cap_id caps[2] , process_t *proc[2] , size_t size ){
	if(size == 0 || size > SHARE_SIZE){
		return NULL;
	}
	ipmm_cap_object_t *imo = virt_malloc(sizeof(ipmm_cap_object_t));
	if(imo == NULL){
		return NULL;
	}
	imo->table = paging_create_table();
	if(imo->table == 0){
		virt_free((pointer)imo);
		return NULL;
	}
	imo->block = vus_alloc_shared(proc[0], proc[1]);
	if(imo->block == 0){
		paging_free_table(imo->table);
		virt_free((pointer)imo);
		return NULL;
	}
	imo->block_size = SHARE_SIZE;
	for(int i = 0; i < 2; i++){
		imo->proc[i] = proc[i];
		imo->cap[i] = caps[i];
		proc[i]->tied |= tied_shared;
		if(i == 0 || proc[1] != proc[0]){
			paging_share_table(proc[i]->page_directory, imo->block, imo->table);
		}
	}
	return imo;
}

void ipmm_object_close( ipmm_cap_object_t *imo , process_t *p , cap_id cap ){
	int side = (imo->proc[0] == p && imo->cap[0].id == cap.id) ? 0 : 1;
	process_t *other = imo->proc[!side];
	imo->proc[side] = NULL;
	if(other != p){ // (or it has both ends)
		paging_share_table(p->page_directory, imo->block, 0);
		vus_free_shared(p, imo->block);
	}
	if(other == NULL){
		paging_free_table(imo->table);
		virt_free((pointer)imo);
	}
}

// (syscalls.c checks the caps these get)
bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian ){
	ipmm_cap_object_t *imo = running_proc()->caps->table[cap.split.index].info.imo;
	*((pointer *)address) = imo->block;
	*((size_t *)size) = imo->block_size;
	*((u8 *)endian) = false; // (it's this machine. Programs' bools are a byte, unlike ours)
	return true;
}

bool ipmm_update( cap_id cap ){
	// both ends are on this machine, so there's nothing to send
	return true;
}
