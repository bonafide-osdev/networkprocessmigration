//              ---- move.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Moving a process from one machine to another: what the two kernels say. (task/move.c has when each of these is done)
//
//	the one that has it              the other one
//	can you take this ? (ask)        yes: it makes an empty process
//	here are some pages (pages)      it has them (for each lot)
//	  and again, for those that have been written to since, while the process is running. Then it's stopped
//	here are the last pages (pages)  it has them
//	  now all of its connections are held (see hold.c)
//	here's the rest (state)          it's ready: it has made everything that it needs
//	it's yours (go)                  it's running
//
// Until it says "go" the first one can still change its mind (cancel), and the process carries on there. Once it has,
// it never runs it again, whether or not the other one got that. So it never runs twice. And once the other one's ready, there's
// nothing left that could go wrong there.
//
// Its caps have the same ids there. What they're for depends on where that is (enum moved_what). A connection
// that had both ends here goes to the other machine now, and one that went there is all there now.
//
// If the other end is on a third machine, the new one claims it from there. That one's been holding it, so it's only then that it sends
// anything more, and that goes to the new one.

// What a process is sent as (after its pages): a process_saved_t, with its threads and caps, then this
typedef struct net_state_s {
	u32 now; // our system.ipc_order: orders are sent as how long ago that was, as that's different on each machine
	u32 maps; // how many net_map_words are next, for which addresses it's been allocated
	u32 objects; // and then how many net_moved_t: what its caps are for
} net_state_t;

typedef struct net_map_words_s {
	u32 first;
	u32 words[PAGE_SIZE / sizeof(u32)];
} net_map_words_t;

enum moved_what {
	moved_here, // its other end is on the machine that it was on (from is what that calls it)
	moved_there, // or on the one that it's going to (to is what that calls it)
	moved_far, // or on a third one (to is what that calls it, and machine is its name)
	moved_both, // or in the same process
	moved_gone, // or it's gone
	moved_self, // it's a cap for the process that's moving
	moved_holder // somebody who has a cap for that process (from is what it's called). The process has no cap for this yet
};

// After each of these are the messages for its end, and then those that it's sent, but haven't been received
typedef struct net_moved_s {
	enum moved_what what;
	cap_id cap; // which of its caps
	cap_id other; // (for moved_both)
	cap_id from, to;
	u32 machine;
	bool process; // is it for a process ?
	bool told[2];
	u32 gone_age;
	u32 count[2]; // how many messages
} net_moved_t;

// Then its data (and 0s, to make that a multiple of 4), and its caps
typedef struct net_moved_mesg_s {
	u32 len, clen, done, cdone;
	u32 age;
} net_moved_mesg_t;

#define ROUND(N) (((N) + 3) & ~(size_t)3)

// ---- The one that has it ----

// A cap that will be for the other machine, once it's there
struct going {
	enum moved_what what;
	cap_id cap;
	ipc_cap_object_t *ico; // (what it's for now. NULL: a process)
	process_t *process;
	cap_id from; // what we'll call it (0: nothing)
};

// (one at a time: see task/move.c)
static struct {
	net_id machine; // (BADHOST: there isn't one)
	u32 number;
	bool answered, failed;
	u32 answer;
	struct going *going;
	u32 count;
	u32 *sent; // a bit for each page that the other machine has something for
	size_t gone; // how far we've looked through that for pages that the process doesn't have now
} out = { .machine = BADHOST };

#define MOVE_PAGES ((system.u_virt_stop - system.u_virt_start) / PAGE_SIZE)

static void send_move(net_id machine, enum net_frame_type type, u32 number, const void *data, size_t size){
	while(grab_lock(&system.p_lock)) ;
	send_frame(machine, &(net_frame_t){ .type = type, .info = number, .size = size }, NULL, data);
	release_lock(&system.p_lock);
}

static void ask(enum net_frame_type type, const void *data, size_t size){
	out.answered = false;
	send_move(out.machine, type, out.number, data, size);
}

void net_move_ask(const process_t *p, net_id machine, size_t pages){
	net_ask_t a = { .arch = NET_ARCH, .size = sizeof(process_saved_t) + sizeof(thread_saved_t) + sizeof(net_moved_t),
		.home = net_name_of(p->home), .pages = pages };
	arch_features(a.features);
	out.machine = machine;
	out.number++;
	out.failed = false;
	out.sent = virt_valloc((MOVE_PAGES / 8 + PAGE_SIZE - 1) & PAGE_MASK); // (it's all 0: see vus_create_map)
	out.gone = 0;
	ask(net_frame_move_ask, &a, sizeof(a));
}

bool net_move_answer(u32 *answer){
	*answer = out.failed ? move_failed : out.answer;
	return out.answered || out.failed;
}

// (the buffer is touched first, as its pages are only there once it's been used)
static void *new_buffer(size_t size){
	if(phys_unused() < 3 * (size / PAGE_SIZE + 1) + SPARE_PAGES){ // (send_frame and the queue have copies of it)
		return NULL;
	}
	void *data = virt_malloc(size);
	if(data != NULL){
		memset(data, 0, size);
	}
	return data;
}

// Does the other machine have something for this page ? (Most of that map's never been used, so there's nothing there)
static bool was_sent(size_t page){
	const u32 *word = &out.sent[page / 32];
	return paging_mapped((pointer)word) && ((*word >> (page % 32)) & 1);
}

// The next page from this one on that it has, but isn't in the process now
static size_t next_gone(const process_t *p, size_t page){
	pointer is;
	bool read_only;
	for(; page < MOVE_PAGES; page++){
		if(!paging_mapped((pointer)&out.sent[page / 32])){
			page = (page / 32 + PAGE_SIZE / sizeof(u32)) / (PAGE_SIZE / sizeof(u32)) * (PAGE_SIZE / sizeof(u32)) * 32 - 1;
		}else if(out.sent[page / 32] == 0){
			page |= 31;
		}else if(was_sent(page)){
			const pointer at = system.u_virt_start + page * PAGE_SIZE;
			if(paging_next_page(p->page_directory, at, &is, &read_only) != at){
				break;
			}
		}
	}
	return page;
}

bool net_move_pages(const process_t *p, pointer *at, enum move_pages which, size_t *sent, u32 *result){
	pointer page;
	bool read_only;
	size_t full = 0;
	*result = move_done;
	if(*at == 0 && (which != pages_last || out.gone >= MOVE_PAGES)){ // (that was all)
		return true;
	}
	net_pages_t *n = (out.sent != NULL) ? new_buffer(NET_PAGES_MAX) : NULL;
	if(n == NULL){
		*result = move_no_memory;
		return true;
	}
	u8 *data = (u8 *)(n + 1);
	while(n->count < NET_MAP_PAGES && *at != 0 && (*at = paging_next_change(p->page_directory, *at, &page, &read_only, which == pages_all)) != 0){
		const void *from = paging_look(page);
		const size_t number = (*at - system.u_virt_start) / PAGE_SIZE;
		if(!page_is_empty(from)){
			memcpy(&data[full++ * PAGE_SIZE], from, PAGE_SIZE);
			n->pages[n->count++] = *at | (read_only ? NET_PAGE_READ_ONLY : 0);
			out.sent[number / 32] |= 1u << (number % 32);
		}else if(was_sent(number)){
			n->pages[n->count++] = *at | NET_PAGE_GONE;
			out.sent[number / 32] &= ~(1u << (number % 32));
		}
		*at += PAGE_SIZE;
	}
	while(which == pages_last && *at == 0 && n->count < NET_MAP_PAGES && (out.gone = next_gone(p, out.gone)) < MOVE_PAGES){
		n->pages[n->count++] = (system.u_virt_start + out.gone++ * PAGE_SIZE) | NET_PAGE_GONE;
	}
	const bool any = (n->count > 0);
	*sent += n->count;
	if(any){
		ask(net_frame_move_pages, n, sizeof(*n) + full * PAGE_SIZE);
	}
	virt_free((pointer)n);
	return !any;
}

// Put something at the end of what's being sent. (data is NULL the first time, to find out how much there is)
struct writer {
	u8 *data;
	size_t size;
};

static void put(struct writer *w, const void *from, size_t size){
	if(w->data != NULL && size > 0){
		memcpy(&w->data[w->size], from, size);
	}
	w->size += ROUND(size);
}

static void put_messages(struct writer *w, ipc_mesg_t *im, bool ours){
	for(; im != NULL; im = im->next){
		const net_moved_mesg_t m = { .len = im->len, .clen = im->clen, .done = im->done, .cdone = im->cdone, .age = system.ipc_order - im->order };
		put(w, &m, sizeof(m));
		put(w, im->data, im->len);
		put(w, im->caps, im->clen * sizeof(cap_id)); // (only the receiver knows those, so if that isn't us they're only counted)
		if(w->data != NULL && ours){
			im->sent = true;
		}
	}
}

static u32 count_messages(const ipc_mesg_t *im){
	u32 count = 0;
	for(; im != NULL; im = im->next){
		count++;
	}
	return count;
}

static void put_going(struct writer *w, const process_t *p, const struct going *g){
	net_moved_t m = { .what = g->what, .cap = g->cap, .from = g->from };
	ipc_cap_object_t *ico = g->ico;
	const cap_t *c = &p->caps->table[g->cap.split.index];
	if(ico == NULL){ // (a cap for a process that's here, or that's been here)
		m.process = true;
		if(g->what != moved_holder){
			m.told[0] = c->told;
			m.gone_age = system.ipc_order - g->process->ended_order;
		}
		put(w, &m, sizeof(m));
		return;
	}
	const int side = ipc_object_end(ico, p, g->cap);
	const bool all = (g->what != moved_there); // (what it's sent there is there)
	if(g->what == moved_far){
		m.to = ico->link[!side].cid;
		m.machine = net_name_of(ico->link[!side].machine);
	}
	m.process = ico->process;
	m.other = ico->cap[!side];
	if(!all){
		m.from = ico->cap[!side];
		m.to = ico->link[!side].cid;
	}
	m.told[0] = ico->told[side];
	m.told[1] = ico->told[!side];
	m.gone_age = system.ipc_order - ico->gone_order;
	m.count[0] = count_messages(ico->mesgs[side]);
	m.count[1] = all ? count_messages(ico->mesgs[!side]) : 0;
	put(w, &m, sizeof(m));
	put_messages(w, ico->mesgs[side], true);
	if(all){
		put_messages(w, ico->mesgs[!side], false);
	}
	if(w->data != NULL){
		ico->late_received[side] = 0; // (from now on it's what has been since this)
	}
}

static u32 put_maps(struct writer *w, const process_t *p){
	const size_t words = (system.u_virt_stop - system.u_virt_start) / PAGE_SIZE / 32;
	u32 count = 0;
	for(size_t i = 0; i < words;){
		const pointer at = (pointer)&p->vmc_map[i];
		size_t n = (PAGE_SIZE - at % PAGE_SIZE) / sizeof(u32); // (as far as the end of that page)
		n = (n < words - i) ? n : words - i;
		if(paging_mapped(at)){ // (or it's never been used)
			put(w, &(u32){ i }, sizeof(u32));
			put(w, &(u32){ n }, sizeof(u32));
			put(w, &p->vmc_map[i], n * sizeof(u32));
			count++;
		}
		i += n;
	}
	return count;
}

// What each cap is for, once it's there
static struct going *add_going(enum moved_what what, cap_id cap, ipc_cap_object_t *ico, process_t *process){
	struct going *g = &out.going[out.count++];
	*g = (struct going){ .what = what, .cap = cap, .ico = ico, .process = process };
	return g;
}

// A new connection, from the other machine to a process (or to whoever has a cap for the one that's going)
static bool new_going(struct going *g, process_t *control){
	ipc_cap_object_t *ico = net_new_link(out.machine, (cap_id){ 0 });
	if(ico == NULL){
		return false;
	}
	const cap_id from = ico->cap[1];
	ico->process = true;
	if(control != NULL){
		if(cap_give_end(ico, 0, control, control_cap_t).id == 0){
			return false;
		}
		ico->control = true;
		process_use(control);
	}
	g->from = from;
	return true;
}

static bool is_object(enum cap_type type){
	return type == ipc_cap_t || type == far_process_cap_t || type == control_cap_t;
}

static bool find_going(process_t *p){
	for(u32 i = 0; i < p->caps->size; i++){
		const cap_t *c = &p->caps->table[i];
		if(c->kernel.type == process_cap_t){
			process_t *is = c->info.process;
			struct going *g = add_going((is == p) ? moved_self : (is->ended ? moved_gone : moved_here), c->id, NULL, is);
			if(g->what == moved_here && !new_going(g, is)){
				return false;
			}
		}else if(is_object(c->kernel.type)){
			ipc_cap_object_t *ico = c->info.ico;
			const int side = ipc_object_end(ico, p, c->id);
			if(ico->proc[!side] == p){
				if(side == 0){ // (or it's there already)
					add_going(moved_both, c->id, ico, NULL);
				}
			}else if(ipc_object_gone(ico, !side)){
				add_going(moved_gone, c->id, ico, NULL);
			}else if(ico->proc[!side] == NULL){
				add_going((ico->link[!side].machine == out.machine) ? moved_there : moved_far, c->id, ico, NULL);
			}else{
				struct going *g = add_going(moved_here, c->id, ico, NULL);
				const cap_t *r = cap_create_r(ico);
				if(r == NULL){
					return false;
				}
				g->from = r->id;
			}
		}
	}
	for(u32 i = 0; i < system.process_count; i++){
		const process_t *who = process_at(i);
		for(u32 j = 0; j < who->caps->size && who != p; j++){
			const cap_t *c = &who->caps->table[j];
			if(c->kernel.type == process_cap_t && c->info.process == p
					&& !new_going(add_going(moved_holder, (cap_id){ 0 }, NULL, NULL), NULL)){
				return false;
			}
		}
	}
	return true;
}

static size_t count_going(const process_t *p){
	size_t count = p->caps->size;
	for(u32 i = 0; i < system.process_count; i++){
		const process_t *who = process_at(i);
		for(u32 j = 0; j < who->caps->size && who != p; j++){
			count += (who->caps->table[j].kernel.type == process_cap_t && who->caps->table[j].info.process == p);
		}
	}
	return count;
}

// Nobody has either end of this, and nobody's told
static void dispose(ipc_cap_object_t *ico){
	for(int i = 0; i < 2; i++){
		if(ico->link[i].machine != BADHOST){
			cap_delete_r(ico->cap[i]);
		}
		ipc_mesgs_free(ico->mesgs[i]);
	}
	virt_free((pointer)ico);
}

// It isn't going (with system.p_lock)
static void undo_going(void){
	for(u32 i = 0; i < out.count; i++){
		const struct going *g = &out.going[i];
		ipc_cap_object_t *ico = (g->from.id != 0) ? cap_find_r(g->from) : NULL;
		if(ico == NULL){
			continue; // (there's nothing new for it, or that process has ended since)
		}else if(g->ico != NULL){
			cap_delete_r(g->from);
		}else if(ico->control){
			cap_end_control(ico);
		}else{
			dispose(ico);
		}
	}
	if(out.going != NULL){
		virt_free((pointer)out.going);
	}
	out.going = NULL;
	out.count = 0;
}

// Make a cap's saved form what it'll be there
static void set_saved_caps(const process_t *p, cap_saved_t *caps){
	for(u32 i = 0; i < p->caps->size; i++){
		if(caps[i].type == process_cap_t && caps[i].info.object != p){
			caps[i].type = far_process_cap_t;
		}
		if(caps[i].type != free_cap_t){
			caps[i].info.object = NULL; // (it finds those by their ids)
		}
	}
}

static void put_state(struct writer *w, const process_t *p){
	const size_t size = process_saved_size(p), at = w->size;
	if(w->data != NULL){
		process_saved_t *s = (process_saved_t *)&w->data[at];
		process_save(p, s);
		s->home = net_name_of(p->home); // (their number for it could be anything)
		set_saved_caps(p, process_saved_caps(s));
	}
	w->size += ROUND(size);
	const size_t header = w->size;
	net_state_t n = { .now = system.ipc_order, .objects = out.count };
	put(w, &n, sizeof(n));
	n.maps = put_maps(w, p);
	for(u32 i = 0; i < out.count; i++){
		put_going(w, p, &out.going[i]);
	}
	if(w->data != NULL){
		memcpy(&w->data[header], &n, sizeof(n));
	}
}

u32 net_move_state(process_t *p){
	struct writer w = { NULL, 0 };
	out.count = 0;
	out.going = new_buffer(count_going(p) * sizeof(struct going) + sizeof(struct going));
	while(grab_lock(&system.p_lock)) ;
	bool ok = (out.going != NULL && find_going(p));
	if(ok){
		put_state(&w, p);
		w.data = new_buffer(w.size);
		ok = (w.data != NULL);
	}
	if(ok){
		const size_t total = w.size;
		w.size = 0;
		put_state(&w, p);
		out.answered = false;
		for(size_t at = 0; at < total; at += NET_STATE_PART){
			const size_t left = total - at;
			const net_frame_t f = { .type = net_frame_move_state, .info = out.number, .from = { total }, .to = { at },
				.size = (left < NET_STATE_PART) ? left : NET_STATE_PART };
			send_frame(out.machine, &f, NULL, &w.data[at]);
		}
		virt_free((pointer)w.data);
	}
	release_lock(&system.p_lock);
	return ok ? move_done : move_no_memory;
}

void net_move_cancel(void){
	if(out.machine == BADHOST){
		return;
	}
	while(grab_lock(&system.p_lock)) ;
	undo_going();
	release_lock(&system.p_lock);
	if(!out.failed){
		send_move(out.machine, net_frame_move_cancel, out.number, NULL, 0);
	}
	out.machine = BADHOST;
}

void net_move_over(void){
	if(out.sent != NULL){
		virt_free((pointer)out.sent);
	}
	out.sent = NULL;
	out.machine = BADHOST;
}

// Someone has a cap for the process: it's on another machine now
static void give_holder(process_t *p, ipc_cap_object_t *ico){
	for(u32 i = 0; i < system.process_count; i++){
		process_t *who = process_at(i);
		for(u32 j = 0; j < who->caps->size && who != p; j++){
			cap_t *c = &who->caps->table[j];
			if(c->kernel.type == process_cap_t && c->info.process == p){
				c->kernel.type = far_process_cap_t;
				c->info.ico = ico;
				ico->proc[0] = who;
				ico->cap[0] = c->id;
				ico->told[0] = c->told;
				process_unuse(p);
				return;
			}
		}
	}
	ipc_mesgs_free(ipc_object_close(ico, 0)); // (it's gone since)
}

void net_move_go(process_t *p){
	ask(net_frame_move_go, NULL, 0);
	while(grab_lock(&system.p_lock)) ;
	for(u32 i = 0; i < out.count; i++){
		const struct going *g = &out.going[i];
		ipc_cap_object_t *ico = g->ico;
		if(g->what == moved_holder){
			give_holder(p, cap_find_r(g->from));
		}else if(ico == NULL){
			process_unuse(g->process);
		}else if(g->what == moved_here){
			const int side = ipc_object_end(ico, p, g->cap);
			ico->proc[side] = NULL;
			ico->cap[side] = g->from;
			ico->link[side] = (net_link_t){ .machine = out.machine };
			net_hold_moved(ico, side);
		}else{
			if(ico->control){
				process_unuse(p);
			}
			dispose(ico);
		}
	}
	cap_forget_all(p);
	virt_free((pointer)out.going);
	out.going = NULL;
	out.count = 0;
	release_lock(&system.p_lock);
}

// ---- The other one ----

// (one for each machine, at most)
typedef struct coming_s {
	struct coming_s *next;
	net_id machine;
	u32 number;
	process_t *process;
	bool lost; // that machine is, so this isn't coming
	bool ready;
	u8 *state;
	size_t size, got;
} coming_t;

static coming_t *coming;

static coming_t *find_coming(net_id machine, u32 number){
	coming_t *c = coming;
	while(c != NULL && !(c->machine == machine && c->number == number && !c->lost)){
		c = c->next;
	}
	return c;
}

static void forget_coming(coming_t *c){
	coming_t **from = &coming;
	while(*from != c){
		from = &(*from)->next;
	}
	*from = c->next;
	if(c->state != NULL){
		virt_free((pointer)c->state);
	}
	virt_free((pointer)c);
}

// It isn't coming, so get rid of what there is
static void drop_coming(coming_t *c){
	process_t *p = c->process;
	while(grab_lock(&system.p_lock)) ;
	for(u32 i = 0; c->ready && i < p->caps->size; i++){
		cap_t *cap = &p->caps->table[i];
		if(cap->kernel.type == process_cap_t){
			process_unuse(p); // (it's for itself, as the others aren't until it's here)
		}else if(is_object(cap->kernel.type) && cap->info.ico != NULL){
			ipc_cap_object_t *ico = cap->info.ico;
			if(ico->proc[1] == p && ico->cap[1].id == cap->id.id){
				continue; // (both ends are)
			}
			if(ico->control && ico->link[1].machine != BADHOST){
				process_unuse(p);
			}
			dispose(ico);
		}
	}
	cap_forget_all(p);
	release_lock(&system.p_lock);
	process_end_threads(p);
	process_end(p);
	forget_coming(c);
}

void net_move_check(void){
	coming_t *c = coming;
	while(c != NULL){
		coming_t *next = c->next;
		if(c->lost){
			drop_coming(c);
		}
		c = next;
	}
}

// Someone's waiting for this
static void tell(thread_t *t, u32 result){
	t->moving = false;
	t->move_answered = true;
	t->moved = result;
	t->move_machine = BADHOST;
	ipc_wake(t->process);
}

void net_move_please(ipc_cap_object_t *ico, u32 to){
	static u32 number = 0;
	thread_t *t = running_thread();
	while(grab_lock(&system.p_lock)) ;
	const int far = (ico->proc[0] != NULL) ? 1 : 0;
	const net_please_t p = { .to = (to != 0) ? to : net_name_of(BADHOST), .asker = net_name_of(BADHOST) };
	t->moving = true;
	t->move_number = ++number;
	t->move_machine = ico->link[far].machine;
	if(ipc_object_gone(ico, far)){
		tell(t, move_failed);
	}else{
		send_about(ico, far, (net_frame_t){ .type = net_frame_please, .info = number, .size = sizeof(p) }, NULL, &p);
	}
	release_lock(&system.p_lock);
}

void recv_result(const net_frame_t *f){
	for(u32 i = 0; i < system.process_count && f->size == sizeof(u32); i++){
		const process_t *p = process_at(i);
		for(size_t j = 0; j < p->rtc; j++){
			thread_t *t = p->thread[j];
			if(t->moving && t->move_machine != BADHOST && t->move_number == f->info){
				tell(t, *(const u32 *)(f + 1));
			}
		}
	}
}

void recv_please(ipc_cap_object_t *ico, const net_frame_t *f){
	const net_please_t *p = (const net_please_t *)(f + 1);
	u32 result = move_failed;
	if(f->size == sizeof(*p)){
		// (it's told when that's done, which is after this connection has gone)
		result = (net_find_machine(p->asker) == BADHOST) ? move_unreachable : process_move_start(ico->proc[0], p->to, p->asker, f->info);
	}
	if(result != move_started){
		send_about(ico, 1, (net_frame_t){ .type = net_frame_result, .info = f->info, .size = sizeof(result) }, NULL, &result);
	}
}

void net_move_result(u32 asker, u32 number, u32 result){
	while(grab_lock(&system.p_lock)) ;
	const net_id machine = net_find_machine(asker);
	if(machine != BADHOST){
		send_frame(machine, &(net_frame_t){ .type = net_frame_result, .info = number, .size = sizeof(result) }, NULL, &result);
	}
	release_lock(&system.p_lock);
}

void net_move_lost(net_id machine){
	for(u32 i = 0; i < system.process_count; i++){
		const process_t *p = process_at(i);
		for(size_t j = 0; j < p->rtc; j++){
			thread_t *t = p->thread[j];
			if(t->moving && t->move_machine != BADHOST && (machine == ALLHOST || t->move_machine == machine)){
				tell(t, move_failed); // (nobody can say)
			}
		}
	}
	for(coming_t *c = coming; c != NULL; c = c->next){
		c->lost = c->lost || machine == ALLHOST || c->machine == machine;
	}
	if(out.machine != BADHOST && (machine == ALLHOST || out.machine == machine)){
		out.failed = true;
		undo_going();
	}
	switch_threads = true;
}

static u32 recv_ask(net_id machine, const net_frame_t *f){
	const net_ask_t *a = (const net_ask_t *)(f + 1);
	const size_t size = sizeof(process_saved_t) + sizeof(thread_saved_t) + sizeof(net_moved_t);
	u32 features[NET_FEATURES];
	if(f->size != sizeof(*a) || a->arch != NET_ARCH || a->size != size){
		return move_unlike;
	}
	arch_features(features);
	for(int i = 0; i < NET_FEATURES; i++){
		if((a->features[i] & ~features[i]) != 0){
			return move_unlike;
		}
	}
	if(!net_is_us(a->home) && net_find_machine(a->home) == BADHOST){
		return move_unreachable;
	}
	if(phys_unused() < a->pages + 2 * SPARE_PAGES){
		return move_no_memory;
	}
	coming_t *c = virt_malloc(sizeof(coming_t));
	process_t *p = (c != NULL) ? arch_process_create(false) : NULL;
	if(p == NULL){
		if(c != NULL){
			virt_free((pointer)c);
		}
		return move_no_memory;
	}
	*c = (coming_t){ .next = coming, .machine = machine, .number = f->info, .process = p };
	coming = c;
	return move_done;
}

static bool recv_pages(const coming_t *c, const net_frame_t *f){
	const net_pages_t *n = (const net_pages_t *)(f + 1);
	const u8 *data = (const u8 *)(n + 1);
	size_t full = 0;
	bool ok = f->size >= sizeof(*n) && n->count <= NET_MAP_PAGES && phys_unused() >= 2 * NET_MAP_PAGES + SPARE_PAGES;
	for(u32 i = 0; ok && i < n->count; i++){
		full += !(n->pages[i] & NET_PAGE_GONE);
	}
	ok = ok && f->size == sizeof(*n) + full * PAGE_SIZE;
	for(u32 i = 0; ok && i < n->count; i++){
		const pointer at = n->pages[i] & PAGE_MASK;
		ok = check_addr(at, PAGE_SIZE);
		if(ok && (n->pages[i] & NET_PAGE_GONE)){
			process_take_page(c->process, at);
		}else if(ok){
			ok = process_give_page(c->process, at, data, (n->pages[i] & NET_PAGE_READ_ONLY) != 0);
			data += PAGE_SIZE;
		}
	}
	return ok;
}

// Get the next part of what was sent. (NULL: there isn't that much)
struct reader {
	const u8 *data;
	size_t size, at;
};

static const void *get(struct reader *r, size_t size){
	if(size > r->size - r->at || ROUND(size) > r->size - r->at){
		r->at = r->size;
		return NULL;
	}
	const void *found = &r->data[r->at];
	r->at += ROUND(size);
	return found;
}

static bool get_messages(struct reader *r, ipc_cap_object_t *ico, int side, u32 count){
	for(u32 i = 0; i < count; i++){
		const net_moved_mesg_t *m = get(r, sizeof(*m));
		if(m == NULL || m->len > IPC_SIZE || m->clen > IPC_SIZE / sizeof(cap_id) || m->done > m->len || m->cdone > m->clen){
			return false;
		}
		const void *data = get(r, m->len), *caps = get(r, m->clen * sizeof(cap_id));
		ipc_mesg_t *im = (data != NULL && caps != NULL) ? ipc_mesg_create(m->len, m->clen) : NULL;
		if(im == NULL){
			return false;
		}
		memcpy(im->data, data, m->len);
		memcpy(im->caps, caps, m->clen * sizeof(cap_id));
		im->done = m->done;
		im->cdone = m->cdone;
		im->sent = true;
		ipc_object_add(ico, side, im);
		im->order = system.ipc_order - m->age;
	}
	return true;
}

static bool get_maps(struct reader *r, process_t *p, u32 count){
	const size_t words = (system.u_virt_stop - system.u_virt_start) / PAGE_SIZE / 32;
	for(u32 i = 0; i < count; i++){
		const u32 *first = get(r, sizeof(u32)), *n = get(r, sizeof(u32));
		if(first == NULL || n == NULL || *n > words || *first > words - *n){
			return false;
		}
		const void *from = get(r, *n * sizeof(u32));
		if(from == NULL){
			return false;
		}
		memcpy(&p->vmc_map[*first], from, *n * sizeof(u32));
	}
	return true;
}

// What one of its caps is for. (NULL: there's no memory, or it's wrong)
static ipc_cap_object_t *get_object(struct reader *r, net_id machine, const net_moved_t *m){
	const bool linked = (m->what == moved_here || m->what == moved_holder);
	const net_id far = (m->what == moved_far) ? net_find_machine(m->machine) : BADHOST;
	if(m->what == moved_far && (far == BADHOST || m->to.id == 0)){
		return NULL;
	}
	ipc_cap_object_t *ico = linked ? net_new_link(machine, m->from) : (far != BADHOST) ? net_new_link(far, m->to)
		: ipc_object_create((cap_id[2]){ { 0 }, { 0 } }, (process_t *[2]){ NULL, NULL });
	if(ico == NULL){
		return NULL;
	}
	ico->process = m->process;
	ico->told[0] = m->told[0];
	ico->told[1] = m->told[1];
	ico->gone_order = system.ipc_order - m->gone_age;
	if(!get_messages(r, ico, 0, m->count[0]) || !get_messages(r, ico, 1, m->count[1])){
		dispose(ico);
		return NULL;
	}
	return ico;
}

// Now that the process has its caps, give it what one's for
static bool give_object(process_t *p, const net_moved_t *m, ipc_cap_object_t *ico){
	if(m->what == moved_holder){
		if(cap_give_end(ico, 0, p, control_cap_t).id == 0){
			return false; // (and it's been closed)
		}
		ico->control = true;
		process_use(p);
		return true;
	}
	cap_t *c = &p->caps->table[m->cap.split.index];
	if(m->what == moved_self){
		c->info.process = p;
		process_use(p);
		return true;
	}
	c->info.ico = ico;
	ico->proc[0] = p;
	ico->cap[0] = m->cap;
	ico->control = (c->kernel.type == control_cap_t);
	if(m->what == moved_both){
		p->caps->table[m->other.split.index].info.ico = ico;
		ico->proc[1] = p;
		ico->cap[1] = m->other;
	}
	return true;
}

// Is this what one of the caps that it's getting is ?
static bool is_saved(const process_saved_t *s, cap_id cap, bool process){
	if(cap.split.index >= s->caps){
		return false;
	}
	const cap_saved_t *c = &process_saved_caps(s)[cap.split.index];
	return c->id.id == cap.id && (process ? c->type == process_cap_t : is_object(c->type));
}

static bool is_right(const process_saved_t *s, const net_moved_t *m){
	return m != NULL && (m->what == moved_holder || (m->what <= moved_holder && is_saved(s, m->cap, m->what == moved_self)
		&& (m->what != moved_both || is_saved(s, m->other, false))));
}

// Make everything that it needs. false: there's no memory, or it makes no sense
static bool make_ready(coming_t *c){
	struct reader r = { c->state, c->size, 0 };
	const process_saved_t *s = get(&r, sizeof(*s));
	if(s == NULL || s->threads == 0 || s->threads > c->size / sizeof(thread_saved_t) || s->caps > c->size / sizeof(cap_saved_t)){
		return false;
	}
	r.at = 0;
	const net_state_t *n = (get(&r, process_saved_length(s)) != NULL) ? get(&r, sizeof(*n)) : NULL;
	if(n == NULL || !(net_is_us(s->home) || net_find_machine(s->home) != BADHOST) || n->objects > c->size / sizeof(net_moved_t) || !get_maps(&r, c->process, n->maps)){
		return false;
	}
	struct { const net_moved_t *m; ipc_cap_object_t *ico; } *made = virt_malloc((n->objects + 1) * sizeof(*made));
	if(made == NULL){
		return false;
	}
	u32 count = 0, given = 0, expected = 0;
	bool ok = true;
	while(grab_lock(&system.p_lock)) ;
	for(; ok && count < n->objects; count += ok){
		const net_moved_t *m = get(&r, sizeof(*m));
		ok = is_right(s, m);
		made[count].m = m;
		made[count].ico = NULL;
		if(ok && m->what != moved_self){
			made[count].ico = get_object(&r, c->machine, m);
			ok = (made[count].ico != NULL);
		}
		expected += (ok && m->what == moved_both) ? 2 : (ok && m->what != moved_holder);
	}
	// (each of the caps that needs one has to have got it)
	for(u32 i = 0; i < s->caps; i++){
		const enum cap_type type = process_saved_caps(s)[i].type;
		expected -= (type == process_cap_t || is_object(type));
		ok = ok && type != ipmm_cap_t;
	}
	release_lock(&system.p_lock);
	ok = ok && expected == 0 && process_load(c->process, s);
	while(grab_lock(&system.p_lock)) ;
	for(; ok && given < count; given += ok){
		ok = give_object(c->process, made[given].m, made[given].ico);
		if(!ok){
			made[given].ico = NULL;
		}
	}
	for(u32 i = given; !ok && i < count; i++){
		if(made[i].ico != NULL){
			dispose(made[i].ico);
		}
	}
	if(!ok && given == 0){
		cap_forget_all(c->process); // (what's in there isn't for anything)
	}
	for(u32 i = given; !ok && given > 0 && i < count; i++){
		if(made[i].m->what != moved_holder && made[i].m->what != moved_self){
			c->process->caps->table[made[i].m->cap.split.index].kernel.type = dead_cap_t;
			if(made[i].m->what == moved_both){
				c->process->caps->table[made[i].m->other.split.index].kernel.type = dead_cap_t;
			}
		}
	}
	release_lock(&system.p_lock);
	c->ready = (given > 0 || ok);
	virt_free((pointer)made);
	return ok;
}

static u32 recv_state(coming_t *c, const net_frame_t *f, bool *finished){
	const size_t total = f->from.id, at = f->to.id;
	*finished = false;
	if(at == 0 && c->state == NULL){
		c->size = total;
		if(total < 0x4000000 && phys_unused() >= 2 * (total / PAGE_SIZE + 1) + SPARE_PAGES){
			c->state = virt_malloc(total);
		}
	}
	if(at != c->got || total != c->size || f->size > total - at){
		*finished = true;
		return move_failed;
	}
	if(c->state != NULL){
		memcpy(&c->state[at], f + 1, f->size);
	}
	c->got += f->size;
	*finished = (c->got == total);
	return (*finished && c->state != NULL && make_ready(c)) ? move_done : move_no_memory;
}

static void swap_ends(ipc_cap_object_t *ico){
#define SWAP(WHAT) do{ __typeof__(ico->WHAT[0]) was = ico->WHAT[0]; ico->WHAT[0] = ico->WHAT[1]; ico->WHAT[1] = was; }while(0)
	SWAP(mesgs);
	SWAP(waiting);
	SWAP(proc);
	SWAP(cap);
	SWAP(link);
	SWAP(told);
	SWAP(held);
	SWAP(late_received);
#undef SWAP
}

// The other end of one of its connections was here. So the two are joined now: what was ours has been held since it was
// sent, and what came with the process is what it hasn't received
static void join(process_t *p, const net_moved_t *m, net_id machine, bool *kill){
	int side;
	cap_t *c = &p->caps->table[m->cap.split.index];
	ipc_cap_object_t *was = c->info.ico;
	ipc_cap_object_t *ico = find_link(machine, m->to, m->from, &side);
	if(ico == NULL){
		return; // (it's gone, and that's what it looks like)
	}
	cap_delete_r(ico->cap[side]);
	ico->link[side].machine = BADHOST;
	ico->held[side] = false;
	ico->late_received[side] = 0;
	ico->late_close = false;
	*kill = *kill || ico->late_kill;
	ico->late_kill = false;
	const bool passes_on = (ico->link[!side].machine != BADHOST);
	process_t *other = ico->proc[!side];
	if(was->control && !passes_on){
		// whoever had a cap for the process has an ordinary one now
		if(other != NULL){
			cap_t *theirs = &other->caps->table[ico->cap[!side].split.index];
			theirs->kernel.type = process_cap_t;
			theirs->info.process = p;
			theirs->told = ico->told[!side];
			process_use(p);
		}
		dispose(ico);
		dispose(was);
		cap_free(p, m->cap);
		return;
	}
	if(ico->control && other != NULL){
		// and so does this one, for a process here
		c->kernel.type = process_cap_t;
		c->info.process = other;
		c->told = was->told[0];
		process_use(other);
		ico->link[side].machine = BADHOST;
		cap_end_control(ico);
		dispose(was);
		return;
	}
	// (what's been sent already is in the messages that came)
	ipc_mesg_t *ours = ico->mesgs[side];
	ico->mesgs[side] = was->mesgs[0];
	ico->waiting[side] = was->waiting[0];
	was->mesgs[0] = NULL;
	while(ours != NULL){
		ipc_mesg_t *next = ours->next;
		ours->next = NULL;
		if(ours->sent){
			virt_free((pointer)ours);
		}else{
			ipc_object_add(ico, side, ours);
		}
		ours = next;
	}
	ico->proc[side] = p;
	ico->cap[side] = m->cap;
	ico->told[side] = was->told[0];
	c->info.ico = ico;
	ico->control = false; // (or that was for a process here, which has ended)
	if(was->control){
		if(side == 1){
			swap_ends(ico); // (the process's end is always the first)
			side = 0;
		}
		ico->control = true;
		process_use(p);
	}
	dispose(was);
	if(passes_on){
		net_hold_joined(ico, side);
	}
}

static void recv_go(coming_t *c){
	process_t *p = c->process;
	struct reader r = { c->state, c->size, 0 };
	const process_saved_t *s = (const process_saved_t *)c->state;
	bool kill = false;
	get(&r, process_saved_length(s));
	const net_state_t *n = get(&r, sizeof(*n));
	for(u32 i = 0; i < n->maps; i++){
		get(&r, sizeof(u32));
		get(&r, *(const u32 *)get(&r, sizeof(u32)) * sizeof(u32));
	}
	p->home = net_find_machine(s->home); // (BADHOST: it's come back)
	while(grab_lock(&system.p_lock)) ;
	for(u32 i = 0; i < p->caps->size; i++){ // (say what we call those that are on the other one)
		const cap_t *cap = &p->caps->table[i];
		if(is_object(cap->kernel.type) && cap->info.ico->link[1].machine == c->machine){
			send_about(cap->info.ico, 1, (net_frame_t){ .type = net_frame_link }, NULL, NULL);
		}
	}
	for(u32 i = 0; i < n->objects; i++){
		const net_moved_t *m = get(&r, sizeof(*m));
		for(u32 j = 0; j < m->count[0] + m->count[1]; j++){
			const net_moved_mesg_t *im = get(&r, sizeof(*im));
			get(&r, im->len);
			get(&r, im->clen * sizeof(cap_id));
		}
		if(m->what == moved_there){
			join(p, m, c->machine, &kill);
		}else if(m->what == moved_far){
			ipc_cap_object_t *ico = p->caps->table[m->cap.split.index].info.ico;
			const u32 was = net_name_of(c->machine);
			if(ico->link[1].machine != BADHOST){ // (or that machine's gone meanwhile)
				send_about(ico, 1, (net_frame_t){ .type = net_frame_claim, .size = sizeof(was) }, NULL, &was);
			}
		}
	}
	for(u32 i = 0; i < system.process_count; i++){
		ipc_wake(process_at(i)); // (it could be waiting to send a cap)
	}
	release_lock(&system.p_lock);
	debug_printf("NET: '%s' has moved here from machine %x\n", p->description, c->machine);
	process_saved_start(p, s);
	forget_coming(c);
	if(kill){
		process_kill(p);
	}
}

bool net_move_recv(net_id machine, const net_frame_t *f){
	if(f->type == net_frame_move_answer){
		if(machine == out.machine && f->info == out.number){
			out.answer = f->from.id;
			out.answered = true;
			switch_threads = true;
		}
		return true;
	}
	u32 answer = move_failed;
	bool finished = true;
	coming_t *c = find_coming(machine, f->info);
	if(f->type == net_frame_move_ask){
		answer = recv_ask(machine, f);
	}else if(c == NULL){
		return true; // (we've said no already)
	}else if(f->type == net_frame_move_pages){
		answer = recv_pages(c, f) ? move_done : move_no_memory;
	}else if(f->type == net_frame_move_state && !c->ready){
		answer = recv_state(c, f, &finished);
	}else if(f->type == net_frame_move_go && c->ready){
		recv_go(c);
		answer = move_done;
	}else if(f->type == net_frame_move_cancel){
		drop_coming(c);
		return true;
	}
	if(!finished){
		return true;
	}
	if(answer != move_done && c != NULL){
		drop_coming(c);
	}
	while(grab_lock(&system.p_lock)) ;
	send_frame(machine, &(net_frame_t){ .type = net_frame_move_answer, .info = f->info, .from = { answer } }, NULL, NULL);
	release_lock(&system.p_lock);
	return true;
}
