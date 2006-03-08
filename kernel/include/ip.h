//              ---- ip.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

struct ipc_buffer {
	size_t size; // how much data is there atm
	size_t msize; // how much data can there be ?
	pointer *data; // where is the data
};

struct ipc_info { // ipc_info the struct cap *
	struct process *p; // process
	cap_id cid; // process's cap id
	struct ipc_buffer buff; // our buffer for thier data (stuff we will read)
};

// stuff used by syscalls.c
bool ipc_reply( cap_id cap , pointer message, size_t size );
size_t ipc_recv( cap_id cap , pointer message , size_t size , bool block );
size_t ipc_send( cap_id cap , pointer message , size_t size );

cap_id ipmm_create( cap_id cap , size_t size );
bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian );
bool ipmm_update( cap_id cap );
bool ipmm_destroy( cap_id cap );


bool ip_init(void);
