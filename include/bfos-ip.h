//              ---- bfos-ip.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// A message that's waiting to be received
typedef struct ipc_mesg_s {
	size_t len; // length of data
	size_t clen; // how many caps (if any) are included ?
	size_t done, cdone; // how much of them has been received
	struct ipc_mesg_s *next; // next mesg (if any)
	u32 order; // when it was sent (see next_order)
	bool sent; // if it's for another machine: it's gone there
	cap_id *caps; // list of caps, whose ids are the receiver's already (after the data)
	u8 data[];
} ipc_mesg_t;

// What the caps at both ends of an IPC connection share. End i is gone (its
// cap was destroyed) when proc[i] is NULL, unless it's on another machine.
// (Then its messages have been sent there, and are kept until they've been received)
typedef struct ipc_cap_object_s {
	ipc_mesg_t *mesgs[2]; // one message queue for each end
	size_t waiting[2]; // how much memory each queue uses
	struct process_s *proc[2]; // which 2 processes use this object
	cap_id cap[2]; // what the capid's are in each process (or in system.rcaps, for another machine)
	net_link_t link[2]; // where each end is, if it's on another machine
	cap_id made; // what the other end's cap is there, once it's been made (see cap_create_us)
	// These are for a process on another machine (see net/process.c)
	bool process; // that's what this is
	bool control; // and it's here: end 0 is its control_cap_t
	struct thread_s *asker; // who's asked for something, and hasn't had the answer
	u32 asks, answers; // how many times that's happened
	bool told[2]; // has it been told that the other end's gone ?
	u32 gone_order; // when an end went
	u32 name; // (for the connection between two machines' cluster programs) what every machine calls the other one
	// These are for when an end's process is being moved (see net/hold.c)
	bool held[2]; // this end's is: nothing goes to it until it's released
	u32 hold, answered; // which time that is, and which was the last one that's been answered
	bool asked; // we're waiting for the machine that has the other end to say that it's held it
	bool refused; // or it's said no,
	bool unreachable; // because it can't talk to where the process is going
	u32 passed[2]; // the last time that this end asked, if we passed that on and there's no answer yet, and
	bool passing[2]; // whether it still wants to know
	u32 late_received[2]; // what to say to it once it's released: how many messages have been received here,
	bool late_kill; // that the process has to end,
	bool late_close; // and that the other end's gone
	lock lock; // (grab system.p_lock first, so that it isn't freed meanwhile)
} ipc_cap_object_t;

// What the caps at both ends of some shared memory share. End i is gone when proc[i] is NULL
typedef struct ipmm_cap_object_s {
	pointer block; // where it is (in both processes)
	size_t block_size;
	pointer table; // the page table that they share (its physical address)
	struct process_s *proc[2]; // which 2 processes use this object
	cap_id cap[2]; // what the capid's are in each process
} ipmm_cap_object_t;

#define IPC_SIZE 16384 // how much memory the messages waiting for an end can use

// stuff used by syscalls.c
// (the caps in 'transfer', if any, go with the message: see libos's syscalls.c)
// These can all have to wait: then the thread's 'again' is set, and the system call is done
// again when there's something new (see syscall_do)
bool ipc_reply( cap_id cap , pointer message , size_t size , cap_id *transfer , size_t transfer_max );
size_t ipc_recv( cap_id *cap , pointer message , size_t size , cap_id *transfer , size_t transfer_max , bool block );
size_t ipc_send( cap_id cap , pointer message , size_t size , cap_id *transfer , size_t transfer_max , bool again );

// (cap_create_us makes one. The addresses are of where to put each detail: endian is a bool, for
// if the other end's a machine that stores numbers the other way around)
bool ipmm_details( cap_id cap , pointer address , pointer size , pointer endian );
bool ipmm_update( cap_id cap );


bool ip_init(void);
// (these are NULL if there's no memory for one)
ipc_cap_object_t *ipc_object_create( cap_id caps[2] , struct process_s *proc[2] );
ipmm_cap_object_t *ipmm_object_create( cap_id caps[2] , struct process_s *proc[2] , size_t size );
// An end's cap is gone, so that process can't use the memory now. It's freed when
// they both are
void ipmm_object_close( ipmm_cap_object_t *imo , struct process_s *p , cap_id cap );
// There's something new for this process's threads that are waiting in ipc_recv
// (a message, or that an end is gone): they look again
void ipc_wake( struct process_s *p );
// A process has ended: whoever has a cap for it gets that as they would a closed connection
void ipc_process_ended( struct process_s *p );
// Is this end gone ? (or is there someone there, on this machine or another)
bool ipc_object_gone( const ipc_cap_object_t *ico , int side );
// Put a message at the end of this end's queue. (With system.p_lock)
void ipc_object_add( ipc_cap_object_t *ico , int side , ipc_mesg_t *im );
// A new message, with room for this. (NULL if there's no memory)
ipc_mesg_t *ipc_mesg_create( size_t size , size_t caps );
// Does a message that has these caps in it have to wait, as one of the ends that it's about is held ?
bool ipc_is_held( cap_id cap , const cap_id *transfer , size_t transfer_max );
// Take the first message off this end's queue
ipc_mesg_t *ipc_object_take( ipc_cap_object_t *ico , int side );
// Free some messages (the caps that are in them aren't)
void ipc_mesgs_free( ipc_mesg_t *im );
// Which end of it a process's cap is, or -1
int ipc_object_end( ipc_cap_object_t *ico , const struct process_s *p , cap_id cap );
// Are there caps in the messages waiting for this end ?
bool ipc_object_has_caps( ipc_cap_object_t *ico , int side );
// An end's cap is gone. It's freed when they both are. Returns the messages that
// were waiting for that end, to be freed: it owns the caps in them (from cdone on)
ipc_mesg_t *ipc_object_close( ipc_cap_object_t *ico , int side );
