//              ---- bfos-task.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Threads that wait for the same thing, in the order that they came
typedef struct thread_queue_s {
	struct thread_s *first;
	struct thread_s *last;
} thread_queue_t;

typedef struct thread_s {
	// Thread information
	bool empty;
	bool paused;
	bool parked; // it would be running, if it wasn't paused
	bool again; // it's waiting in a system call, which is done again once it's awake
	struct process_s * process; // what process i belong to

	// Context information
	task_stack_t kernel_stack; // my stack for when i end up in kernel mode
	pointer user_stack; // user-mode stack
	struct task_fpu_s *fpu_data; // fpu and sse data for save/restore, or NULL if it hasn't used them

	// The number of times this thread has run
	int times_scheduled;

	// Whatever the program wants to know about this thread
	pointer data;

	// Its process's cap for it
	cap_id id;

	// Our end of the connection that it's waiting for another machine to make the other
	// end of (0: it isn't), and whether it's tried before (see cap_create_us)
	cap_id making;
	bool making_again;
	size_t sent; // how much of what it's mapping in a process on another machine is there

	bool unsent; // it's in ipc_send, and hasn't been able to send it yet
	bool stopped; // it could run, but its process is frozen

	bool moving; // it's asked for a process to be moved, and that hasn't been done yet
	bool move_answered; // or it has,
	u32 moved; // and this is how it went (enum move_result)
	net_id move_machine; // another machine's been asked to do it (BADHOST: we're doing it),
	u32 move_number; // and this is what we called that

	time_t sleep_till;

	// The queue that it's on, and its place there. (NULL: it's running, or parked)
	thread_queue_t *queue;
	struct thread_s * next;
	struct thread_s * prev;
		
	lock lock;
} thread_t;

enum proc_priority {
	finished_yesterday, finished_now, finished_soon, finished_later, finished_next_week, finished_next_year, finished_never
};

#define PROCESS_DESCRIPTION_LENGTH 16

// Memory that a driver has told a device about. The device can still write to it after the driver
// has crashed, so nothing else gets it until whoever has a cap for the process lets go of that: by
// then they've stopped the device
typedef struct device_memory_s {
	struct device_memory_s *next;
	pointer address; // where the process has it
	pointer start; // and where it really is
	size_t size;
} device_memory;

// What a process can be allowed to do. (The loader can do all of it, and gives the drivers what they need)
enum process_rights {
	right_hardware = 1, // use physical memory, I/O ports and IRQs
	right_modules = 2, // read what the boot loader loaded
	right_machines = 4, // connect this machine to others
	right_all = 7
};

typedef struct process_s {
	enum proc_priority priority; // my priority
	pointer page_directory; // where my page directory at ? (physical location)
	u32 rights; // what i can do (process_rights): it's the same from when i have a thread
	size_t rtc; // how many threads do i have ?
	thread_t **thread; // my threads
	size_t pages; // Amount of virtual memory used by this process
	size_t ptab; // The number of page tables used
	u32 *vmc_map; // which pages of my virtual memory are in use (see mm/user.c)
	lock vmc_lock;
	u32 shared[32]; // which blocks of SHARE_SIZE are shared with ipmm (a bit for each)
	int page_faults;
	bool kernel; // is it kernel-level(true) or user-level(false) 
	lock lock; // lock to prevent conflicting changes
	cap_table_t *caps;
	size_t users; // how many threads i have, and caps there are for me
	bool dead; // i had threads, and they've all ended (or i never will have any)
	bool ended; // and everything i had is freed: whoever has a cap for me can be told
	u32 ended_order; // when that was (see next_order)
	net_id home; // the machine that i'm running for (BADHOST: this one)
	bool orphan; // that's lost, so i have to end
	bool frozen; // i'm being moved, so my threads don't run (see move.c)
	bool copying; // its memory's being sent to another machine, while it runs: see find_runnable
	time_t turn; // when it last had one, if it is
	bool finished; // i'm on system.finished, which has the next one
	struct process_s *next_finished;
	s64 clock; // how far my time is from this machine's (if i've come from another one)
	struct io_range_s *ports; // which I/O ports it has
	struct device_memory_s *device_memory; // what i've asked for with palloc
	u32 tied; // why i can't go to another machine (see enum move_tied)
	char description[PROCESS_DESCRIPTION_LENGTH + 1]; // what i am, for debugging
	thread_queue_t ipc_queue; // my threads that are waiting for a message
} process_t;

// What a process has had that belongs to this machine. (It stays that way: nothing knows whether it still uses it)
enum move_tied {
	tied_memory = 1, // physical memory (palloc)
	tied_ports = 2, // I/O ports
	tied_irq = 4, // an IRQ that it's waited for
	tied_module = 8, // a module that the boot loader loaded
	tied_net = 16, // it connects us to the other machines
	tied_shared = 32 // memory that it shares with another process
};

// stuff used by syscalls.c
cap_id thread_create( pointer start , pointer stack );
bool thread_pause( cap_id cap );
bool thread_resume( cap_id cap );
bool thread_sleep( pointer msec );
void thread_delete_self(void);
bool thread_delete( cap_id cap );
bool yield(void);

void set_description( process_t *p , const char *description ); // (only its first 16 chars)
// (machine_type can be a machine: its net_id, in hex. These can all wait for another one)
cap_id process_create( bool force_local , pointer machine_type , size_t mt_size , bool again );
bool process_map( cap_id cap , pointer start , pointer lstart , size_t size , bool read_only , bool again );
bool process_thread_create( cap_id cap , pointer start , pointer stack , bool again );
bool process_allow( cap_id cap , pointer rights ); // (process_rights)

// A process ends when its last thread does: the caps and memory that it has are freed.
// It's deleted once there are no caps for it either. (Both of those are a bit later, by
// process_collect, as it can be the one that's running)
void process_use(process_t *p);
void process_unuse(process_t *p);
void process_end(process_t *p);
// Keep these pages (each has a reference, for this) until the process is deleted, or it frees all of them
// at once. false: there's no memory to remember them with
bool process_keep(process_t *p, pointer address, pointer start, size_t size);
void process_unkeep(process_t *p, pointer address, size_t size); // it has freed this
void process_unkeep_all(process_t *p);
void process_collect(void);
// End all of its threads (which can include the one that's running), and so the process
void process_kill(process_t *p);
bool process_destroy( cap_id cap );
// Move a process (0: the one that's running) to another machine. The program finds out how that went, in the
// same way as lib's sys/os.h has it: for move_is_tied, why (the bits of enum move_tied) is above it
enum move_result {
	move_failed, // this kernel can't do it (yet)
	move_done,
	move_is_tied, // it has something that belongs to this machine
	move_no_machine, // there isn't one with that number
	move_no_memory, // it doesn't have room
	move_busy, // something else is being moved, or it's waiting for another machine to do something
	move_silent, // that machine, or one that it's connected to, isn't answering
	move_unlike, // that machine's processor can't do everything that this one can (or its kernel's different)
	move_unreachable, // a machine that it's connected to, or belongs to, can't talk to that one
	move_started // (only in the kernel) nothing's wrong so far
};
#define MOVE_WHY_SHIFT 8
// machine is what every machine calls it (see net_machine_up). (If that's 0, it's taken apart and put together again on this one, which is what the tests do)
u32 process_move( cap_id cap , u32 machine , bool again );
// Start doing it, for a thread here (the one that's running, if asker is 0), or for the machine with that name, which calls it number.
// (move_started: whoever asked is told later. Otherwise it's over)
u32 process_move_start( process_t *p , u32 machine , u32 asker , u32 number );
// Do what process_move asked for, if anything has (once nothing's running)
void process_move_now(void);
// Is this thread waiting for another machine to do what it's asked ? (It isn't stopped until it has the answer)
bool thread_is_asking(const thread_t *t);
// This process has ended, so it can't be moved
void process_move_ended(const process_t *p);
// This thread's gone, so it won't find out
void process_move_forget(thread_t *t);
// Put a copy of this page in a process. false: there's no memory
bool process_give_page(process_t *p, pointer start, const void *data, bool read_only);
void process_take_page(process_t *p, pointer start); // (what process_give_page gave it)
bool page_is_empty(const void *page); // is it all 0 ?
// End everything that's running here for a machine (or for any: ALLHOST)
void process_end_all(net_id home);

u32 my_cpu_id(void);


void timer_interrupt(u8 irq);
void task_switch(void);
void enqueue_thread(thread_t *t); // it can run now, after the others (once it isn't paused)
// The running thread stops until something wakes it. It's still running until this
// system call ends, and what that returns is what the thread gets once it's awake
void wait_on(thread_queue_t *q);
void sleep_until(time_t time);
void wake_threads(thread_queue_t *q); // all of them
void wake_threads_first(thread_queue_t *q); // they run before any others
pointer kstack_alloc(void);
void kstack_free(pointer addr);
bool task_init(void);

// A thread that's being moved
typedef struct thread_saved_s {
	cap_id id;
	bool paused;
	bool again;
	bool asleep;
	bool asked; // it's the one that asked for this
	time_t sleep; // for how much longer
	bool unsent;
	size_t sent;
	pointer data;
	ARCH_THREAD_SAVED
} thread_saved_t;

// And a process. Its memory isn't in this
typedef struct process_saved_s {
	char description[PROCESS_DESCRIPTION_LENGTH + 1];
	enum proc_priority priority;
	net_id home;
	time_t time; // what it thinks the time is
	u32 threads, caps;
	cap_id first_free_cap;
	// After this: thread_saved_t threads[threads]; cap_saved_t caps[caps];
} process_saved_t;

size_t process_saved_size(const process_t *p);
size_t process_saved_length(const process_saved_t *s); // the same, once it's been saved
cap_saved_t *process_saved_caps(const process_saved_t *s);
void process_save(const process_t *p, process_saved_t *to);
bool process_load(process_t *p, const process_saved_t *from); // (false: there's no memory)
void process_saved_start(process_t *p, const process_saved_t *from); // now its threads can run
void process_end_threads(process_t *p); // (and so the process)


// stuff from arch
void arch_thread_save(const thread_t *t, thread_saved_t *to);
// A thread like that, which isn't on a queue. (NULL: there's no memory)
thread_t *arch_thread_load(process_t *p, const thread_saved_t *from);
void thread_load(thread_t *t);
process_t *arch_process_create(bool kernel);
void arch_process_delete(process_t *p);
cap_t *arch_thread_create(process_t *p, pointer start, pointer stack);
void arch_thread_delete(thread_t *t); // (it isn't in any queue)
void arch_idle(void); // wait for interrupts, after this one

// macro's
#define process_at(P) (system.process[P])
#define thread_at(P,T) (&system.process[P].thread[T])
#define running_proc() (running_thread()->process)
#define running_thread() (system.cpu[my_cpu_id()].current_t)
