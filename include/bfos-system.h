//              ---- bfos-system.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// the one struct that tells us where EVERYTHING is and ALL about it
typedef struct {
	pointer k_virt_start; // where does the kernel's virtual memory start ?
	pointer k_virt_stop; // where does it end ?
	pointer u_virt_start; // where does the users virtual memory start ?
	pointer u_virt_stop; // where does it end ?
	time_t time; // current kernel time
	process_t **process; // process list
	lock p_lock; // lock for the process list
	u32 process_count; // how many processes
	process_t *finished; // those that have something for process_collect to free
	bool orphans; // are there any processes that have to end ? (see process_end_all)
	u32 ipc_order; // the last message's (see next_order)
	cap_table_t *rcaps; // all the remote caps
	ipc_cap_object_t *net; // the program that connects us to the network (NULL: there isn't one)
	u16 cpu_count; // how many cpus this system has
	arch_cpu_t *cpu; // array of cpu structs
	arch_sys_t arch; // stuff that is arch-specific
} system_t;


extern system_t system;

#define current_int system.cpu[my_cpu_id()].interrupt
#define curr_stack system.cpu[my_cpu_id()].stack
#define switch_threads system.cpu[my_cpu_id()].switch_thread

bool system_init(void);
