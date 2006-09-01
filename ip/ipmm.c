//              ---- ipmm.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

cap_id ipmm_create( cap_id cap , size_t size ){
	debug_printf("ipmm_create: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", cap.id, size);
	return (cap_id){ 0 };
}

ipmm_cap_object_t *ipmm_object_create( cap_id caps[2] , process_t *proc[2] ){
	debug_printf("ipmm_object_create: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", caps[0].id, caps[1].id);
	return NULL;
}

bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian ){
	debug_printf("ipmm_details: NOT IMPLEMENTED (0x%lx, 0x%lx, 0x%lx, 0x%lx)\n", cap.id, address, size, endian);
	return false;
}

bool ipmm_update( cap_id cap ){
	debug_printf("ipmm_update: NOT IMPLEMENTED (0x%lx)\n", cap.id);
	return false;
}

bool ipmm_destroy( cap_id cap ){
	debug_printf("ipmm_destroy: NOT IMPLEMENTED (0x%lx)\n", cap.id);
	return false;
}
