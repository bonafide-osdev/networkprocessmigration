//              ---- process.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Processes that one machine makes on another. The one that makes it has a far_process_cap_t, which is an
// end of a connection to the process's control_cap_t. So the caps that it's given are made as
// they are for any other connection (see cap_create_us), and either side finds out if the other's
// gone. What's here is what's only for processes: making them, their memory, and starting them.
//
// Each thing that's asked has an answer (a net_frame_made), and whoever asked waits for it. The next
// isn't asked until then: so a machine only gets as much as it has room for, and can say no. (Other than ending
// it, which can't fail)
//
// The cap can go to other processes, and machines, in the same way as any end. If that's where the
// process is, it's an ordinary cap for it there. And one for a process that's here can go to another
// machine: that's a new connection, to another control_cap_t.
//
// The process belongs to the machine that made it, even once that has no cap for it: when that
// machine's lost, it's ended (see process_end_all). Its own caps all go back there, so nothing else
// needs it.

// Answers (net_frame_made's info)
#define ASK_DONE 1
#define ASK_FAILED 2

// Leave some memory (in pages) for the kernel, and whatever's running already
#define SPARE_PAGES 64

bool net_wait(void){
	running_thread()->again = true;
	wait_on(&running_proc()->ipc_queue);
	return false;
}

cap_id net_process_create(net_id machine, bool again){
	const cap_id none = { 0 };
	process_t *p = running_proc();
	thread_t *t = running_thread();
	int side;
	ipc_cap_object_t *ico;
	while(grab_lock(&system.p_lock)) ;
	if(again){
		const cap_id cap = t->making;
		ico = cap_far_process(cap);
		if(ico != NULL && ico->made.id == 0 && !ipc_object_gone(ico, 1)){
			net_wait();
			release_lock(&system.p_lock);
			return none;
		}
		t->making.id = 0;
		release_lock(&system.p_lock);
		if(ico != NULL && ico->made.id != 0){
			ico->told[0] = false;
		}
		if(ico == NULL || ico->made.id != 0){
			return (ico != NULL) ? cap : none;
		}
		cap_destroy(cap); // (it's said no, or it's gone)
		return none;
	}
	// (is it one that we can talk to ?)
	ico = (find_link(machine, none, (cap_id){ FIRST_LINK }, &side) != NULL) ? net_new_link(machine, none) : NULL;
	if(ico != NULL){
		ico->process = true;
	}
	if(ico != NULL && (t->making = cap_give_end(ico, 0, p, far_process_cap_t)).id != 0){
		ico->told[0] = true; // (they don't know about it until there's an answer)
		ico->asks++;
		send_about(ico, 1, (net_frame_t){ .type = net_frame_process, .info = NET_ARCH }, NULL, NULL);
		net_wait();
	}
	release_lock(&system.p_lock);
	return none;
}

// Which end of it the process is at, for whoever has the cap
static int far_end(const ipc_cap_object_t *ico){
	return (ico->proc[0] != NULL) ? 1 : 0;
}

// Can this thread ask for something now ? Or it has, and this says how that went
enum turn { turn_ask, turn_wait, turn_done, turn_failed };

static enum turn take_turn(ipc_cap_object_t *ico){
	thread_t *t = running_thread();
	if(ipc_object_gone(ico, far_end(ico))){
		ico->asker = NULL;
		return turn_failed;
	}
	if(ico->asks != ico->answers || (ico->asker != NULL && ico->asker != t)){
		return turn_wait;
	}
	if(ico->asker == NULL){
		return turn_ask;
	}
	ico->asker = NULL;
	ipc_wake(running_proc()); // (another thread could be waiting to ask)
	return (ico->made.id == ASK_DONE) ? turn_done : turn_failed;
}

static void ask(ipc_cap_object_t *ico, enum net_frame_type type, const void *data, size_t size){
	ico->asker = running_thread();
	ico->asks++;
	ico->made.id = 0;
	send_about(ico, far_end(ico), (net_frame_t){ .type = type, .size = size }, NULL, data);
	net_wait();
}

void net_forget_thread(process_t *p, thread_t *t){
	for(u32 i = 0; i < p->caps->size; i++){
		cap_t *c = &p->caps->table[i];
		if(c->kernel.type == far_process_cap_t && c->info.ico->asker == t){
			c->info.ico->asker = NULL; // (the next one still waits for the answer)
			ipc_wake(p);
		}
	}
}

static bool is_empty(pointer page){
	const u32 *data = (const u32 *)page;
	size_t i = 0;
	while(i < PAGE_SIZE / sizeof(u32) && data[i] == 0){
		i++;
	}
	return i == PAGE_SIZE / sizeof(u32);
}

// Send some of our pages. false: there's no memory
static bool send_pages(ipc_cap_object_t *ico, pointer start, pointer lstart, size_t pages, bool read_only){
	// (send_frame has its own copy too. If that has no memory, there's no network)
	if(phys_unused() < 2 * NET_MAP_PAGES + SPARE_PAGES){
		return false;
	}
	net_map_t *m = virt_malloc(NET_MAP_MAX);
	if(m == NULL){
		return false;
	}
	*m = (net_map_t){ .start = start, .pages = pages, .read_only = read_only };
	u8 *to = (u8 *)(m + 1);
	for(size_t i = 0; i < pages; i++){
		const pointer from = lstart + i * PAGE_SIZE;
		// (one that's never been used isn't there)
		if(!paging_mapped(from) || is_empty(from)){
			m->empty |= 1u << i;
		}else{
			memcpy(to, (void *)from, PAGE_SIZE);
			to += PAGE_SIZE;
		}
	}
	ask(ico, net_frame_map, m, to - (u8 *)m);
	virt_free((pointer)m);
	return true;
}

bool net_process_map(cap_id cap, pointer start, pointer lstart, size_t size, bool read_only, bool again){
	const size_t pages = (size - 1) / PAGE_SIZE + 1;
	thread_t *t = running_thread();
	bool ok = false;
	while(grab_lock(&system.p_lock)) ;
	ipc_cap_object_t *ico = cap_far_process(cap);
	if(!again){
		t->sent = 0;
	}
	enum turn turn = take_turn(ico);
	if(turn == turn_done){
		t->sent += NET_MAP_PAGES;
		ok = (t->sent >= pages);
		turn = ok ? turn_done : turn_ask;
	}
	if(turn == turn_ask){
		const size_t left = pages - t->sent, done = t->sent * PAGE_SIZE;
		send_pages(ico, start + done, lstart + done, (left < NET_MAP_PAGES) ? left : NET_MAP_PAGES, read_only);
	}else if(turn == turn_wait){
		net_wait();
	}
	release_lock(&system.p_lock);
	return ok;
}

bool net_process_start(cap_id cap, pointer start, pointer stack, bool again){
	while(grab_lock(&system.p_lock)) ;
	ipc_cap_object_t *ico = cap_far_process(cap);
	const enum turn turn = take_turn(ico);
	if(turn == turn_ask){
		ask(ico, net_frame_start, &(net_start_t){ start, stack }, sizeof(net_start_t));
	}else if(turn == turn_wait){
		net_wait();
	}
	release_lock(&system.p_lock);
	return turn == turn_done;
}

void net_process_kill(cap_id cap){
	while(grab_lock(&system.p_lock)) ;
	ipc_cap_object_t *ico = cap_far_process(cap);
	if(!ipc_object_gone(ico, far_end(ico))){ // (or it's ended already)
		send_about(ico, far_end(ico), (net_frame_t){ .type = net_frame_kill }, NULL, NULL);
	}
	release_lock(&system.p_lock);
}

// What the other machine does with those

static void answer(ipc_cap_object_t *ico, bool ok){
	send_about(ico, 1, (net_frame_t){ .type = net_frame_made, .info = ok ? ASK_DONE : ASK_FAILED }, NULL, NULL);
}

void recv_process(net_id machine, const net_frame_t *f){
	process_t *p = NULL;
	if(f->info == NET_ARCH && phys_unused() >= 2 * SPARE_PAGES){
		release_lock(&system.p_lock); // (this needs it. Nothing else can run meanwhile)
		p = arch_process_create(false);
		while(grab_lock(&system.p_lock)) ;
	}
	if(p == NULL){
		debug_printf("NET: can't make a process for machine %x\n", machine);
		refuse_end(machine, f->from);
		return;
	}
	p->home = machine;
	process_use(p); // (this is the other machine's cap for it: see cap_delete)
	ipc_cap_object_t *ico = net_new_link(machine, f->from);
	if(ico == NULL){
		refuse_end(machine, f->from);
		process_unuse(p);
		return;
	}
	if(cap_give_end(ico, 0, p, control_cap_t).id == 0){
		process_unuse(p); // (and that's told the other machine)
		return;
	}
	ico->process = ico->control = true;
	send_about(ico, 1, (net_frame_t){ .type = net_frame_link }, NULL, NULL);
	answer(ico, true);
}

// Put a copy of this page in a process
static bool give_page(process_t *p, pointer start, const u8 *data, bool read_only){
	process_t *me = running_proc();
	void *copy = virt_valloc(PAGE_SIZE);
	if(copy == NULL){
		return false;
	}
	memcpy(copy, data, PAGE_SIZE);
	const pointer page = paging_phys_addr((pointer)copy);
	running_proc() = p; // (paging_map works on the running process)
	const bool ok = paging_map(start, page, USER_MODE | PRESENT | (read_only ? 0 : WRITABLE));
	running_proc() = me;
	virt_free((pointer)copy); // (the process has it now)
	return ok;
}

void recv_map(ipc_cap_object_t *ico, const net_frame_t *f){
	const net_map_t *m = (const net_map_t *)(f + 1);
	const u8 *data = (const u8 *)(m + 1);
	size_t left = f->size - sizeof(*m);
	bool ok = f->count == 0 && f->size >= sizeof(*m) && m->pages <= NET_MAP_PAGES && m->start % PAGE_SIZE == 0
		&& check_addr(m->start, m->pages * PAGE_SIZE) && phys_unused() >= m->pages + SPARE_PAGES;
	if(ok){
		vus_falloc(ico->proc[0], m->start, m->pages * PAGE_SIZE);
	}
	for(size_t i = 0; ok && i < m->pages; i++){
		if(!(m->empty & (1u << i))){ // (or it's all 0s when it's first used)
			ok = left >= PAGE_SIZE && give_page(ico->proc[0], m->start + i * PAGE_SIZE, data, m->read_only);
			data += PAGE_SIZE;
			left -= PAGE_SIZE;
		}
	}
	answer(ico, ok);
}

void recv_start(ipc_cap_object_t *ico, const net_frame_t *f){
	const net_start_t *s = (const net_start_t *)(f + 1);
	const bool ok = f->count == 0 && f->size == sizeof(*s) && check_addr(s->start, 1)
		&& (s->stack == 0 || check_addr(s->stack - 1, 1))
		&& arch_thread_create(ico->proc[0], s->start, s->stack) != NULL;
	if(ok){
		debug_printf("NET: started a program for machine %x\n", ico->link[1].machine);
	}
	answer(ico, ok);
}

void recv_kill(ipc_cap_object_t *ico){
	process_t *p = ico->proc[0];
	release_lock(&system.p_lock); // (this needs it. Nothing else can run meanwhile)
	process_kill(p);
	while(grab_lock(&system.p_lock)) ;
}
