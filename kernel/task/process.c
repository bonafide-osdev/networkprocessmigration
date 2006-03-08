//              ---- process.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

cap_id process_create( bool force_local , pointer machine_type , size_t mt_size ){
	// first we need to determine if there is someone else who will take this process
	net_id bhost = BADHOST;
	if(!force_local && (bhost = better_host()) != BADHOST){
		// ok bhost is better to run a new process on
		// so we will send it there
		print("process_create: network start NOT IMPLEMENTED\n");
		return (cap_id){ 0 };
	}else{
		// either localhost was forced, or we are the best host to start on
		
	}
	
	print("process_create: NOT IMPLEMENTED\n");
	return (cap_id){ 0 };
}

bool process_map( cap_id cap , pointer start , pointer lstart , size_t size ){
	print("process_map: NOT IMPLEMENTED\n");
	return false;
}

