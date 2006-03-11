//              ---- task.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

struct thread {
	// Thread information
	bool empty;
	bool paused;
	struct process * process; // what process i belong to

	// Context information
	struct task_stack kernel_stack; // my stack for when i end up in kernel mode
	pointer user_stack; // user-mode stack

	// The number of times this thread has run
	int times_scheduled;

	time_t sleep_till;

	// The thread's place in whatever queue it's waiting on.
	struct thread * next;
	struct thread * prev;
		
	lock lock;
};

enum proc_priority {
	finished_yesterday, finished_now, finished_soon, finished_later, finished_next_week, finished_next_year, finished_never
};

struct process {
	enum proc_priority priority; // my priority
	pointer page_directory; // where my page directory at ? (physical location)
	size_t rtc; // how many threads do i have ?
	struct thread **thread; // my threads
	size_t pages; // Amount of virtual memory used by this process
	size_t ptab; // The number of page tables used
	pointer vmc_page; // page which contains the virtual memory usage map
	int page_faults;
	bool kernel; // is it kernel-level(true) or user-level(false) 
	lock lock; // lock to prevent conflicting changes
	struct cap_table *caps;
};

// stuff used by syscalls.c
cap_id thread_create( pointer start , pointer stack );
bool thread_pause( cap_id cap );
bool thread_resume( cap_id cap );
bool thread_sleep( pointer msec );
void thread_delete_self(void);
bool thread_delete( cap_id cap );
bool yield(void);

cap_id process_create( bool force_local , pointer machine_type , size_t mt_size );
bool process_map( cap_id cap , pointer start , pointer lstart , size_t size );
bool process_thread_create( cap_id cap , pointer start , pointer stack );

u32 my_cpu_id(void);


void timer_interrupt(u8 irq);
bool enqueue_thread(struct thread *t, enum proc_priority pir);
pointer kstack_alloc(void);
void kstack_free(pointer addr);
bool task_init(void);

// stuff from arch
void thread_load(struct thread *t);
struct process *arch_process_create(bool kernel);
struct cap *arch_thread_create(struct process *p, pointer start, pointer stack, bool real_thread);

// macro's
#define process_at(P) (system.process[P])
#define thread_at(P,T) (&system.process[P].thread[T])
#define running_proc() (running_thread()->process)
#define running_thread() (system.cpu[my_cpu_id()].current_t)
