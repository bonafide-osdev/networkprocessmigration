//              ---- ipmm.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

cap_id ipmm_create( cap_id cap , size_t size ){
	print("ipmm_create: NOT IMPLEMENTED\n");
	return (cap_id){ 0 };
}

bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian ){
	print("ipmm_details: NOT IMPLEMENTED\n");
	return false;
}

bool ipmm_update( cap_id cap ){
	print("ipmm_update: NOT IMPLEMENTED\n");
	return false;
}

bool ipmm_destroy( cap_id cap ){
	print("ipmm_destroy: NOT IMPLEMENTED\n");
	return false;
}
