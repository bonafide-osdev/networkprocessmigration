//              ---- move.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Moving a process that's running. It's stopped, all that it's made of is saved, a new process gets that, and
// then the old one ends. The program can't tell, and nor can whatever it's connected to.
//
// That's easy to do between two threads' turns, as nothing's in the middle of anything then. A thread is
// its registers, and if it's waiting for something, it does that system call again (see syscall_do).
//
// (Only on the same machine, so far)

// What there is to do
static struct {
	process_t *process; // (NULL: nothing)
	thread_t *asker; // who wants to know (NULL: it's gone)
} wanted;

// ---- What a process is saved as ----

typedef struct process_saved_s {
	char description[PROCESS_DESCRIPTION_LENGTH + 1];
	enum proc_priority priority;
	net_id home;
	time_t time; // what it thinks the time is
	u32 threads, caps;
	cap_id first_free_cap;
	// After this: thread_saved_t threads[threads]; cap_saved_t caps[caps];
} process_saved_t;

static size_t saved_size(const process_t *p){
	return sizeof(process_saved_t) + p->rtc * sizeof(thread_saved_t) + p->caps->size * sizeof(cap_saved_t);
}

static thread_saved_t *saved_threads(const process_saved_t *s){
	return (thread_saved_t *)(s + 1);
}

static cap_saved_t *saved_caps(const process_saved_t *s){
	return (cap_saved_t *)(saved_threads(s) + s->threads);
}

static void save_thread(const thread_t *t, thread_saved_t *to){
	to->id = t->id;
	to->paused = t->paused;
	to->again = t->again;
	to->asked = (t == wanted.asker);
	to->asleep = is_asleep(t);
	to->sleep = (to->asleep && t->sleep_till > get_time()) ? t->sleep_till - get_time() : 0;
	to->sent = t->sent;
	to->data = t->data;
	arch_thread_save(t, to);
}

static void save(const process_t *p, process_saved_t *to){
	memcpy(to->description, p->description, sizeof(to->description));
	to->priority = p->priority;
	to->home = p->home;
	to->time = get_time() + p->clock;
	to->threads = p->rtc;
	to->caps = p->caps->size;
	to->first_free_cap = p->caps->first_free_cap;
	for(size_t i = 0; i < p->rtc; i++){
		save_thread(p->thread[i], &saved_threads(to)[i]);
	}
	cap_save_all(p, saved_caps(to));
}

// false: there's no memory
static bool load(process_t *p, const process_saved_t *from){
	set_description(p, from->description);
	p->priority = from->priority;
	p->home = from->home;
	p->clock = from->time - get_time();
	for(u32 i = 0; i < from->threads; i++){
		const thread_saved_t *s = &saved_threads(from)[i];
		thread_t *t = arch_thread_load(p, s);
		if(t == NULL){
			return false;
		}
		t->id = s->id;
		t->paused = s->paused;
		t->again = s->again;
		t->sent = s->sent;
		t->data = s->data;
	}
	return cap_load_all(p, saved_caps(from), from->caps, from->first_free_cap);
}

// Now they can run
static void start_threads(process_t *p, const process_saved_t *from){
	for(u32 i = 0; i < from->threads; i++){
		const thread_saved_t *s = &saved_threads(from)[i];
		if(s->asked){
			p->thread[i]->moved = move_done;
		}
		if(s->asleep){
			sleep_thread(p->thread[i], get_time() + s->sleep);
		}else{
			enqueue_thread(p->thread[i]); // (one that was waiting looks at whether it still has to)
		}
	}
}

// ---- Its memory ----

// How much does it have, in pages ? (With its page tables)
static size_t count_pages(const process_t *p){
	size_t count = 0;
	pointer page, last = 0;
	bool read_only;
	for(pointer at = system.u_virt_start; (at = paging_next_page(p->page_directory, at, &page, &read_only)) != 0; at += PAGE_SIZE){
		count += (at / 0x400000 != last) ? 2 : 1;
		last = at / 0x400000;
	}
	return count;
}

// Which addresses it's allocated
static void copy_map(process_t *to, const process_t *from){
	const size_t words = (system.u_virt_stop - system.u_virt_start) / PAGE_SIZE / 32;
	for(size_t i = 0; i < words; i++){
		if((pointer)&from->vmc_map[i] % PAGE_SIZE == 0 && !paging_mapped((pointer)&from->vmc_map[i])){
			i += PAGE_SIZE / sizeof(u32) - 1; // (it's never been used, so it's all 0, and so is the new one)
		}else if(from->vmc_map[i] != 0){
			to->vmc_map[i] = from->vmc_map[i];
		}
	}
}

static bool copy_memory(process_t *to, const process_t *from){
	pointer page;
	bool read_only;
	copy_map(to, from);
	for(pointer at = system.u_virt_start; (at = paging_next_page(from->page_directory, at, &page, &read_only)) != 0; at += PAGE_SIZE){
		const void *data = paging_look(page);
		if(!page_is_empty(data) && !process_give_page(to, at, data, read_only)){
			return false;
		}
	}
	return true;
}

// ---- Moving it ----

// Is a thread waiting for another machine to do something ?
static bool is_asking(const process_t *p){
	for(size_t i = 0; i < p->rtc; i++){
		if(p->thread[i]->making.id != 0){
			return true;
		}
	}
	for(u32 i = 0; i < p->caps->size; i++){
		const cap_t *c = &p->caps->table[i];
		if(c->kernel.type == far_process_cap_t && c->info.ico->asker != NULL){
			return true;
		}
	}
	return false;
}

// Is there anything to stop it ? (move_done: no)
static u32 can_move(const process_t *p){
	if(p->kernel || p->rtc == 0 || p->orphan){ // (it might not have started yet)
		return move_failed;
	}
	if(p->tied != 0){
		return move_is_tied | (p->tied << MOVE_WHY_SHIFT);
	}
	return is_asking(p) ? move_busy : move_done;
}

static void delete_threads(process_t *p){
	while(p->rtc > 0){
		thread_t *t = p->thread[0];
		dequeue_thread(t);
		arch_thread_delete(t); // (which takes it out of the list, and the last one ends the process)
	}
}

// Make another process that's the same, and end this one
static u32 move_here(process_t *old){
	const size_t size = saved_size(old);
	// (there's a table of caps for each, and the kernel's own memory for the threads)
	if(phys_unused() < count_pages(old) + 3 * (size / PAGE_SIZE + 1) + SPARE_PAGES){
		return move_no_memory;
	}
	process_saved_t *saved = virt_malloc(size);
	process_t *new = (saved != NULL) ? arch_process_create(false) : NULL;
	bool ok = (new != NULL && copy_memory(new, old));
	if(ok){
		save(old, saved);
		ok = load(new, saved);
	}
	if(ok){
		while(grab_lock(&system.p_lock)) ;
		cap_take_all(new, old);
		release_lock(&system.p_lock);
		start_threads(new, saved);
		if(running_proc() == old){
			running_thread() = NULL; // (it's in a queue, as all of them are)
		}
		wanted.asker = (wanted.asker != NULL && wanted.asker->process == old) ? NULL : wanted.asker; // (it's been told)
		delete_threads(old);
	}else if(new != NULL){
		cap_forget_all(new);
		delete_threads(new);
		process_end(new);
	}
	if(saved != NULL){
		virt_free((pointer)saved);
	}
	return ok ? move_done : move_no_memory;
}

void process_move_forget(thread_t *t){
	if(wanted.asker == t){
		wanted.asker = NULL;
	}
}

void process_move_now(void){
	process_t *p = wanted.process;
	if(p == NULL){
		return;
	}
	u32 result = can_move(p); // (it could have changed)
	if(result == move_done){
		result = move_here(p);
	}
	if(wanted.asker != NULL){
		wanted.asker->moved = result;
		wanted.asker->moving = false;
		ipc_wake(wanted.asker->process);
	}
	wanted.process = NULL;
	wanted.asker = NULL;
}

u32 process_move( cap_id cap , net_id machine , bool again ){
	thread_t *t = running_thread();
	if(again){
		if(t->moving){ // (it was something else that woke it)
			net_wait();
		}
		return t->moved;
	}
	if(cap_far_process(cap) != NULL){
		return move_failed; // (not yet)
	}
	process_t *p = (cap.id == 0) ? running_proc() : running_proc()->caps->table[cap.split.index].info.process;
	const u32 can = can_move(p);
	if(can != move_done){
		return can;
	}
	if(machine != BADHOST){
		return net_has_machine(machine) ? move_failed : move_no_machine;
	}
	// (this is done as soon as this thread's stopped)
	wanted.process = p;
	wanted.asker = t;
	t->moving = true;
	net_wait();
	return move_failed; // (nobody gets this)
}
