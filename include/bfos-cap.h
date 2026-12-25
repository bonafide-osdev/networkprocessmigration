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
	// (these are only in our own rcaps: programs just have an ipc_cap_t. See ipc_cap_object_t's link)
	remote_cap_t,
	// A process on another machine: info.ico connects us to its control_cap_t
	// (cap_check says that it's a process_cap_t)
	far_process_cap_t,
	// That's in a process here that another machine made, for as long as it has a cap for it.
	// The process can't use it, or find it
	control_cap_t,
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
	} info;
	struct {
		enum cap_type type; // What type of cap is this?
	} kernel;
	bool told; // (a process's, if it's on this machine) do they know that it's ended ?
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
// create a cap in the remote caps, for the end of a connection that's on another machine
cap_t *cap_create_r(ipc_cap_object_t *ico);
void cap_delete_r(cap_id cap);
void cap_free(struct process_s *p, cap_id cap); // only this: what it was for is somewhere else now
// Find one of those (NULL: there isn't one)
ipc_cap_object_t *cap_find_r(cap_id cap);
// One in a process that's being moved (see task/move.c)
typedef struct cap_saved_s {
	cap_id id;
	enum cap_type type;
	bool told;
	union {
		cap_id next; // (free ones)
		void *object; // what it's for. (A thread's is found by its id)
	} info;
} cap_saved_t;
// Save a process's table (there's room for all of it), and make that another's. false: there's no memory.
// It's only a copy: they aren't the second one's until cap_take_all, which can't go wrong. If that isn't called, cap_forget_all is,
// for the one that doesn't have them
void cap_save_all(const struct process_s *p, cap_saved_t *to);
bool cap_load_all(struct process_s *p, const cap_saved_t *from, u32 size, cap_id first_free);
void cap_take_all(struct process_s *to, struct process_s *from);
void cap_forget_all(struct process_s *p);
// Give an end of a connection that nobody has to a process. Returns the id it has there. (0: it
// can't have it, so that end's closed. This is with system.p_lock)
cap_id cap_give_end(ipc_cap_object_t *ico, int side, struct process_s *p, enum cap_type type);
// Give someone a cap for a process that was on its way to another machine, or has come from there. The rest is
// the same as cap_give_end
cap_id cap_give_process(ipc_cap_object_t *ico, int side, struct process_s *p);
// The machine that made a process doesn't have a cap for it now. (With system.p_lock)
void cap_end_control(ipc_cap_object_t *ico);
// The connection for one of our caps, if it's a process on another machine. (NULL: it isn't)
ipc_cap_object_t *cap_far_process(cap_id cap);
// One of our caps is going in a message to another machine. false: it can't
bool cap_send_end(cap_id cap, net_id machine, net_end_t *moved);
