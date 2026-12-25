//              ---- move.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Moving a process that's running to another machine

u32 process_move( cap_id cap , net_id machine ){
	if(cap_far_process(cap) != NULL){
		return move_failed; // (not yet)
	}
	const process_t *p = (cap.id == 0) ? running_proc() : running_proc()->caps->table[cap.split.index].info.process;
	if(p->tied != 0){
		return move_is_tied | (p->tied << MOVE_WHY_SHIFT);
	}
	return net_has_machine(machine) ? move_failed : move_no_machine;
}
