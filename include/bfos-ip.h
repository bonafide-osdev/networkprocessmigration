//              ---- bfos-ip.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// What the caps at both ends of an IPC connection share. End i is gone (its
// cap was destroyed) when proc[i] is NULL
typedef struct ipc_cap_object_s {
	bool dual_object; // are we mirrored somewhere else (remote host is other end)
	void *buffer[2]; // what's waiting for each end to receive it
	size_t buff_size[2]; // how much of each buffer is used
	size_t buff_msize[2]; // max size of each buffer
	struct process_s *proc[2]; // which 2 processes use this object
	struct thread_s *thread[2]; // which threads are waiting for this object
	cap_id cap[2]; // what the capid's are in each process
	lock lock; // (grab system.p_lock first, so that it isn't freed meanwhile)
} ipc_cap_object_t;

// What the caps at both ends of some shared memory share
typedef struct ipmm_cap_object_s {
	pointer block[2]; // which addresses is this ipmm talking about
	size_t block_size[2]; // size of each block
	struct process_s *proc[2]; // which 2 processes use this object
	cap_id cap[2]; // what the capid's are in each process
} ipmm_cap_object_t;

#define IPC_SIZE 2048 // how much can wait to be received (half a page)

// stuff used by syscalls.c
bool ipc_reply( cap_id cap , pointer message, size_t size );
size_t ipc_recv( cap_id *cap , pointer message , size_t size , bool block );
size_t ipc_send( cap_id cap , pointer message , size_t size );

cap_id ipmm_create( cap_id cap , size_t size );
bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian );
bool ipmm_update( cap_id cap );
bool ipmm_destroy( cap_id cap );


bool ip_init(void);
// (these are NULL if there's no memory for one)
ipc_cap_object_t *ipc_object_create( cap_id caps[2] , struct process_s *proc[2] );
ipmm_cap_object_t *ipmm_object_create( cap_id caps[2] , struct process_s *proc[2] );
// Which end of it a process's cap is, or -1
int ipc_object_end( ipc_cap_object_t *ico , struct process_s *p , cap_id cap );
// An end's cap is gone. It's freed when they both are
void ipc_object_close( ipc_cap_object_t *ico , int side );
