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
// First its threads are stopped, other than any that are waiting for another machine to do something, which carry on until that's
// done. Then all of its connections are held (see net/hold.c). Up to there it can still be called off, and then it
// carries on as it was.
//
// If it's going to another machine, what's said to that one is in net/move.c. Its memory goes before the connections are held, so that
// they aren't for long.

#define PATIENCE 500 // how long another machine can take to answer, in 100ths of a second

// Most of its memory is sent while it's still running. Then what it's changed since is sent, and so on, until there's this little of that
// (in pages), or it isn't getting to be less, or it's been done this often. Then it's stopped for the rest
#define ROUND_SMALL 256
#define ROUNDS_MAX 5

// What's being moved. (One at a time)
static struct {
	process_t *process; // (NULL: nothing, or it's gone)
	thread_t *asker; // who wants to know (NULL: it's gone, or it's on another machine)
	u32 asker_name, number; // (which has this name, and calls this that. 0: it isn't)
	u32 name; // where to
	net_id machine; // and what we call that (BADHOST: it stays here)
	enum { // what to do next
		move_none,
		move_asking, // see if that machine can take it
		move_copying, // send its memory while it runs
		move_stopping,
		move_finishing, // wait until its threads aren't doing anything
		move_memory,
		move_holding, // hold its connections, and then send the rest
		move_going, // let it go
		move_going_on // find out if it's running there
	} state;
	bool waiting; // the other machine has to answer first
	time_t since; // when it last got anywhere
	pointer at; // how much of its memory has been sent
	u32 round; // and how many times
	size_t sent, before; // how many pages, this time and the last
	time_t stopped; // when it was
} wanted;

// ---- What a process is saved as ----

size_t process_saved_size(const process_t *p){
	return sizeof(process_saved_t) + p->rtc * sizeof(thread_saved_t) + p->caps->size * sizeof(cap_saved_t);
}

size_t process_saved_length(const process_saved_t *s){
	return sizeof(process_saved_t) + s->threads * sizeof(thread_saved_t) + s->caps * sizeof(cap_saved_t);
}

static thread_saved_t *saved_threads(const process_saved_t *s){
	return (thread_saved_t *)(s + 1);
}

cap_saved_t *process_saved_caps(const process_saved_t *s){
	return (cap_saved_t *)(saved_threads(s) + s->threads);
}

static void save_thread(const thread_t *t, thread_saved_t *to){
	to->id = t->id;
	to->paused = t->paused;
	to->again = t->again;
	to->asked = (t == wanted.asker);
	to->asleep = is_asleep(t);
	to->sleep = (to->asleep && t->sleep_till > get_time()) ? t->sleep_till - get_time() : 0;
	to->unsent = t->unsent;
	to->sent = t->sent;
	to->data = t->data;
	arch_thread_save(t, to);
}

void process_save(const process_t *p, process_saved_t *to){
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
	cap_save_all(p, process_saved_caps(to));
}

bool process_load(process_t *p, const process_saved_t *from){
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
		t->unsent = s->unsent;
		t->sent = s->sent;
		t->data = s->data;
	}
	return cap_load_all(p, process_saved_caps(from), from->caps, from->first_free_cap);
}

void process_saved_start(process_t *p, const process_saved_t *from){
	for(u32 i = 0; i < from->threads; i++){
		const thread_saved_t *s = &saved_threads(from)[i];
		if(s->asked){
			p->thread[i]->moved = move_done;
			p->thread[i]->move_answered = true;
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

bool thread_is_asking(const thread_t *t){
	const process_t *p = t->process;
	bool is = (t->making.id != 0 || (t->moving && t->move_machine != BADHOST));
	for(u32 i = 0; i < p->caps->size && !is; i++){
		const cap_t *c = &p->caps->table[i];
		is = (c->kernel.type == far_process_cap_t && c->info.ico->asker == t);
	}
	return is;
}

// Has every thread stopped ?
static bool is_still(const process_t *p){
	for(size_t i = 0; i < p->rtc; i++){
		if(thread_is_asking(p->thread[i])){
			return false;
		}
	}
	return true;
}

// Is there anything to stop it ? (move_done: no)
static u32 can_move(const process_t *p){
	if(p->kernel || p->rtc == 0 || p->orphan){ // (it might not have started yet)
		return move_failed;
	}
	if(p->tied != 0){
		return move_is_tied | (p->tied << MOVE_WHY_SHIFT);
	}
	return move_done;
}

// Hold all of its connections, or release them. (New ones can come until those have all been held)
static enum hold_state hold_all(process_t *p, bool hold){
	enum hold_state all = hold_done;
	while(grab_lock(&system.p_lock)) ;
	for(u32 i = 0; i < p->caps->size && (all == hold_done || all == hold_asked); i++){
		const cap_t *c = &p->caps->table[i];
		if(c->kernel.type != ipc_cap_t && c->kernel.type != far_process_cap_t && c->kernel.type != control_cap_t){
			continue;
		}
		const int side = ipc_object_end(c->info.ico, p, c->id);
		if(!hold){
			net_release(c->info.ico, side);
			continue;
		}
		net_hold(c->info.ico, side, wanted.name);
		const enum hold_state state = net_hold_state(c->info.ico, side);
		if(state != hold_done){
			all = state;
		}
	}
	release_lock(&system.p_lock);
	return all;
}

void process_end_threads(process_t *p){
	while(p->rtc > 0){
		thread_t *t = p->thread[0];
		dequeue_thread(t);
		arch_thread_delete(t); // (which takes it out of the list, and the last one ends the process)
	}
}

// Make another process that's the same, and end this one
static u32 move_here(process_t *old){
	const size_t size = process_saved_size(old);
	// (there's a table of caps for each, and the kernel's own memory for the threads)
	if(phys_unused() < count_pages(old) + 3 * (size / PAGE_SIZE + 1) + SPARE_PAGES){
		return move_no_memory;
	}
	thread_t *me = running_thread(); // (or nothing is)
	running_thread() = old->thread[0]; // (paging_map needs one)
	process_saved_t *saved = virt_malloc(size);
	process_t *new = (saved != NULL) ? arch_process_create(false) : NULL;
	bool ok = (new != NULL && copy_memory(new, old));
	if(ok){
		process_save(old, saved);
		ok = process_load(new, saved);
	}
	if(ok){
		while(grab_lock(&system.p_lock)) ;
		cap_take_all(new, old);
		release_lock(&system.p_lock);
		process_saved_start(new, saved);
		hold_all(new, false);
		if(me != NULL && me->process == old){
			me = NULL; // (it's in a queue, as all of them are)
		}
		wanted.asker = (wanted.asker != NULL && wanted.asker->process == old) ? NULL : wanted.asker; // (it's been told)
		process_end_threads(old);
	}else if(new != NULL){
		cap_forget_all(new);
		process_end_threads(new);
		process_end(new);
	}
	running_thread() = me;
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

// Do the next part of it, if that can be done now. true: that's all, and this is how it went
static bool next_state(process_t *p, u32 *result){
	const bool late = get_time() - wanted.since >= PATIENCE;
	if(wanted.waiting){
		if(!net_move_answer(result)){
			*result = move_silent;
			return late && wanted.state != move_going_on; // (once it's gone, all that's left is to find out)
		}
		if(*result != move_done || wanted.state == move_going_on){
			return true;
		}
		wanted.waiting = false;
		wanted.since = get_time();
	}
	switch(wanted.state){
		case move_asking:
			net_move_ask(p, wanted.machine, count_pages(p));
			wanted.waiting = true;
			wanted.at = system.u_virt_start;
			wanted.round = 0;
			wanted.sent = 0;
			wanted.state = move_copying;
			p->copying = true;
			return false;
		case move_copying:
			if(!net_move_pages(p, &wanted.at, (wanted.round == 0) ? pages_all : pages_changed, &wanted.sent, result)){
				wanted.waiting = true;
				return false;
			}else if(*result != move_done){
				return true;
			}
			wanted.round++;
			if(wanted.sent <= ROUND_SMALL || wanted.round >= ROUNDS_MAX || (wanted.round > 1 && wanted.sent > wanted.before / 4 * 3)){
				wanted.state = move_stopping;
			}
			wanted.before = wanted.sent;
			wanted.sent = 0;
			wanted.at = system.u_virt_start;
			wanted.since = get_time();
			return false;
		case move_stopping:
			p->copying = false;
			freeze_threads(p);
			wanted.stopped = get_time();
			wanted.state = move_finishing;
			// fall through
		case move_finishing:
			if(!is_still(p)){
				*result = move_busy;
				return late;
			}
			*result = can_move(p); // (it could have changed)
			if(*result != move_done){
				return true;
			}
			wanted.at = system.u_virt_start;
			wanted.since = get_time();
			wanted.state = move_memory;
			// fall through
		case move_memory:
			if(wanted.machine != BADHOST && !net_move_pages(p, &wanted.at, pages_last, &wanted.sent, result)){
				wanted.waiting = true;
				return false;
			}else if(wanted.machine != BADHOST && *result != move_done){
				return true;
			}
			wanted.since = get_time();
			wanted.state = move_holding;
			// fall through
		case move_holding:
			switch(hold_all(p, true)){
				case hold_done:
					break;
				case hold_asked:
					*result = move_silent;
					return late;
				case hold_unreachable:
					*result = move_unreachable;
					return true;
				default:
					*result = move_busy;
					return true;
			}
			*result = (wanted.machine == BADHOST) ? move_here(p) : net_move_state(p);
			if(wanted.machine == BADHOST || *result != move_done){
				return true;
			}
			wanted.waiting = true;
			wanted.state = move_going;
			return false;
		case move_going:
			net_move_go(p);
			if(wanted.asker != NULL && wanted.asker->process == p){
				wanted.asker = NULL; // (it's told there)
			}
			wanted.process = NULL;
			process_end_threads(p);
			wanted.waiting = true;
			wanted.state = move_going_on;
			return false;
		default:
			return true;
	}
}

static void finish_move(u32 result){
	process_t *p = wanted.process;
	if(p != NULL && result != move_done){ // it carries on
		net_move_cancel();
		hold_all(p, false);
		p->copying = false;
		thaw_threads(p);
	}
	if(result == move_done && wanted.machine != BADHOST){
		debug_printf("NET: it was stopped for %i0 ms, for the last %i pages (it was copied %i times before that)\n",
			(u32)(get_time() - wanted.stopped), (u32)wanted.sent, wanted.round);
	}
	net_move_over();
	if(wanted.asker != NULL){
		wanted.asker->moved = result;
		wanted.asker->moving = false;
		wanted.asker->move_answered = true;
	}else if(wanted.asker_name != 0){
		net_move_result(wanted.asker_name, wanted.number, result);
	}
	wanted.process = NULL;
	wanted.asker = NULL;
	wanted.state = move_none;
	// (that one's waiting, and anything that has a cap for it could be, to do something to it)
	for(u32 i = 0; i < system.process_count; i++){
		ipc_wake(process_at(i));
	}
}

void process_move_now(void){
	u32 result;
	net_move_check();
	if(wanted.state != move_none && next_state(wanted.process, &result)){
		finish_move(result);
	}
}

void process_move_ended(const process_t *p){
	if(wanted.process == p){
		finish_move(move_failed);
	}
}

u32 process_move_start( process_t *p , u32 machine , u32 asker , u32 number ){
	const u32 can = can_move(p);
	const net_id to = net_find_machine(machine);
	if(can != move_done){
		return can;
	}else if(net_is_us(machine)){
		return move_done; // (it's there already)
	}else if(to == BADHOST && machine != 0){
		return move_no_machine;
	}else if(wanted.state != move_none){
		return move_busy;
	}
	// (this starts as soon as this thread's stopped)
	wanted.process = p;
	wanted.asker = (asker == 0) ? running_thread() : NULL;
	wanted.asker_name = asker;
	wanted.number = number;
	wanted.name = machine;
	wanted.machine = to;
	wanted.state = (to == BADHOST) ? move_stopping : move_asking;
	wanted.waiting = false;
	wanted.since = get_time();
	switch_threads = true;
	return move_started;
}

u32 process_move( cap_id cap , u32 machine , bool again ){
	thread_t *t = running_thread();
	if(again && t->move_answered){
		t->move_answered = false;
		return t->moved;
	}else if(again && t->moving){ // (it was something else that woke it)
		net_wait();
		return move_failed; // (nobody gets this)
	}
	ipc_cap_object_t *ico = cap_far_process(cap);
	if(ico != NULL){
		if(!ico->held[!ipc_object_end(ico, t->process, cap)]){ // (or someone else is moving it now)
			net_move_please(ico, machine);
		}
		net_wait();
		return move_failed;
	}
	if(cap.id != 0 && !cap_check(cap, process_cap_t)){
		return move_failed; // (it's ended, while we were waiting)
	}
	const u32 started = process_move_start((cap.id == 0) ? t->process : t->process->caps->table[cap.split.index].info.process, machine, 0, 0);
	if(started == move_started){
		t->moving = true;
		net_wait();
	}
	return started;
}
