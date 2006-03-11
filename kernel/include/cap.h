//              ---- cap.h ----
// this source code (making up part the NPM kernel)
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

struct cap {
	atomic_t k_ref_count; // Number of references the kernel is holding
	                      // to this cap, can't be deleted while != 0.
	atomic_t k_write_count; // Is the kernel trying to change the cap?
	
	union { // Type-specific information
		struct ipc_info ipc; // info about this cap

		// The index of next free cap in the table.
		struct { cap_id next; } free;

		// The process itself, or thread itself.
		struct process * process;
		struct thread * thread;
		struct {
			u32 netid; // the remotes machine id
			cap_id cid; // the cap_id that the remote kernel has in its rcaps table
		} remote;
	} info;
	struct {
		enum cap_type type; // What type of cap is this?
	} kernel;
	cap_id id; // the clients id for this cap;
};

// An array of capabilities (one array per process)
struct cap_table {
	struct cap * table;
	u32 size;
	cap_id first_free_cap;
};

// stuff used by syscalls.c
#define any_cap_t 0xFF
#define check_cap(C , T) cap_check((cap_id){ C }, T)
bool cap_check(cap_id cap, int type); // is there one with this id, of this type?
cap_id *cap_create_us( cap_id cap );
cap_id cap_move( cap_id cap_donate , cap_id cap_to );
bool cap_destroy( cap_id cap );


bool cap_init(void);
struct cap_table *create_captable(void);
// create a cap in struct process *->caps of type 'type'
struct cap *create_cap(enum cap_type type);
// create a cap in a non-running process
struct cap *create_cap_p(struct process *p, enum cap_type type);
// create a remote cap in system.caps of type 'type' (warning this is referenced by kernel != us)
struct cap *create_rcap(enum cap_type type);
