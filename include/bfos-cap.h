//              ---- bfos-cap.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Caps can be different types.
enum cap_type {
	// A process (can do things like setting priority)
	process_cap_t,
	// A thread (each thread gets automatically added into the processes cap list, threads are LOCAL-PROCESS-ONLY)
	thread_cap_t,
	// A memory region (at least it will be with the region MM)
	region_cap_t,
	// An IPC target
	ipc_cap_t,
	// An IPMM target
	ipmm_cap_t,
	// An all-purpose clone of another cap
	// (this is used for caps that don't know how to clone themselves,
	// like everything apart from IPC)
	clone_cap_t,
	// The remote cap, a special cap, that actualy connects to a cap in the other system's system.rcaps table
	remote_cap_t,
	// The null cap, might not need this
	null_cap_t,
	// An empty slot in the table
	free_cap_t,
	// A slot that has version 0xfff, so we can't reuse it safely
	// because there might still be old caps pointing at it
	dead_cap_t
};

typedef struct cap_s {
	atomic_t k_ref_count; // Number of references the kernel is holding
	                      // to this cap, can't be deleted while != 0.
	atomic_t k_write_count; // Is the kernel trying to change the cap?
	
	union { // Type-specific information
		ipc_cap_object_t *ico; // info about this ipc
		ipmm_cap_object_t *imo; // info about this ipmm

		// The index of next free cap in the table.
		struct { cap_id next; } free;

		// The process itself, or thread itself.
		struct process_s * process;
		struct thread_s * thread;
		struct {
			u32 netid; // the remotes machine id
			cap_id cid; // the cap_id that the remote kernel has in its rcaps table
		} remote;
	} info;
	struct {
		enum cap_type type; // What type of cap is this?
	} kernel;
	cap_id id; // the clients id for this cap;
} cap_t;

// An array of capabilities (one array per process)
typedef struct cap_table_s {
	cap_t * table;
	u32 size;
	cap_id first_free_cap;
	struct ipc_mesg_s *dropped; // messages for caps that are gone (see delete_caps)
} cap_table_t;

// stuff used by syscalls.c
#define any_cap_t 0xFF
#define check_cap(C , T) cap_check((cap_id){ C }, T)
bool cap_check(cap_id cap, int type); // is there one with this id, of this type?
bool cap_create_us( cap_id cap , pointer caps , enum cap_type type , size_t size ); // (size: for ipmm)
cap_id cap_move( cap_id cap_donate , cap_id cap_to );
bool cap_destroy( cap_id cap );


bool cap_init(void);
void cap_delete_thread(struct process_s *p, struct thread_s *t); // the caps for a thread that's gone
void cap_delete_all(struct process_s *p); // all of them, when it's ended
cap_table_t *cap_create_table(void);
void cap_free_table(cap_table_t *t); // (once those have been deleted)
// create a cap in the running process, of type 'type'
cap_t *cap_create(enum cap_type type);
// create a cap in a non-running process
cap_t *cap_create_p(struct process_s *p, enum cap_type type);
