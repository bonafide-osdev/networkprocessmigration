//              ---- ipc.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

bool ipc_reply( cap_id cap , pointer message, size_t size ){
	print("ipc_reply: NOT IMPLEMENTED\n");
	return false;
}

size_t ipc_recv( cap_id cap , pointer message , size_t size , bool block ){
	print("ipc_recv: NOT IMPLEMENTED\n");
	return false;
}

size_t ipc_send( cap_id cap , pointer message , size_t size ){
	print("ipc_send: NOT IMPLEMENTED\n");
	return false;
}
