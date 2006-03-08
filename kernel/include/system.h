//              ---- system.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// the one struct that tells us where EVERYTHING is and ALL about it
typedef struct {
	pointer memsize; // how much memory do we have total (pointer is always the bitwidth of the processor)
	pointer memused; // how much memory is currently in use
	time_t time; // current kernel time
	struct process **process; // process list
	lock p_lock; // lock for the process list
	u32 process_count; // how many processes
	struct cap_table *rcaps; // all the remote caps
	u16 cpu_count; // how many cpus this system has
	struct arch_cpu *cpu; // array of cpu structs
	struct arch_sys arch; // stuff that is arch-specific
} system_t;


extern system_t system;

#define current_int system.cpu[my_cpu_id()].interrupt
#define curr_stack system.cpu[my_cpu_id()].stack

bool system_init(void);
