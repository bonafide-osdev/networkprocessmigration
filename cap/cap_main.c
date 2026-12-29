//              ---- cap_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) cap_init(void){
	// (the cap that connects to the network is system.net, once a program asks for it)
	// this is where the other ends remote_cap_t's connect to
	system.rcaps = cap_create_table();
	return true;
}

// Free the caps of a table from 'first' on, each one linked to the next
static void init_free_caps(cap_table_t *t, u32 first){
	for(u32 i = first; i < t->size; i++){
		t->table[i].info.free.next.id = 0;
		t->table[i].info.free.next.split.index = i+1;
		t->table[i].k_ref_count = 0;
		t->table[i].k_write_count = 0;
		t->table[i].kernel.type = free_cap_t;
		t->table[i].id.id = 0;
		t->table[i].id.split.index = i;
	}
	t->table[t->size-1].info.free.next.split.version = 0xFFF;
	t->first_free_cap.id = 0;
	t->first_free_cap.split.index = first;
}

// Make a table (or a new one, with no caps) a page bigger
static bool expand_table(cap_table_t *t){
	cap_t *old = t->table;
	size_t old_size = t->size;
	size_t used = old_size * sizeof(cap_t);
	size_t bytes = ((used + PAGE_SIZE - 1) / PAGE_SIZE + 1) * PAGE_SIZE;
	cap_t *bigger = virt_valloc(bytes);
	if(bigger == NULL){
		return false;
	}
	for(pointer i = 0; i < bytes; i += PAGE_SIZE){
		pointer page = phys_alloc();
		if(page == 0){
			virt_free((pointer)bigger);
			return false;
		}
		paging_map((pointer)bigger + i, page, WRITABLE | PRESENT);
		phys_free(page); // the mapping keeps it now
	}
	if(old != NULL){
		memcpy(bigger, old, used);
		virt_free((pointer)old);
	}
	t->table = bigger;
	t->size = bytes / sizeof(cap_t);
	init_free_caps(t, old_size);
	return true;
}

// Take a cap from a table, making the table bigger if it's full
static cap_t *take_table_cap(cap_table_t *t, enum cap_type type){
	if(t->first_free_cap.split.version == 0xFFF){
		// need to allocate some more caps, a page outta do
		if(!expand_table(t)){
			return NULL;
		}
	}
	cap_t *c = &t->table[t->first_free_cap.split.index];
	t->first_free_cap.id = c->info.free.next.id;
	c->info.process = NULL;
	c->told = false;
	c->kernel.type = type;
	c->id.split.version++;
	return c;
}

static cap_t *take_cap(process_t *p, enum cap_type type){
	if(p->dead){ // (its caps have been deleted, or are about to be)
		return NULL;
	}
	return take_table_cap(p->caps, type);
}

cap_t *cap_create(enum cap_type type){
	if(running_thread() == NULL){
		return NULL;
	}
	return take_cap(running_proc(), type);
}

cap_t *cap_create_p(process_t *p, enum cap_type type){
	if(p == NULL){
		return NULL;
	}
	return take_cap(p, type);
}

cap_t *cap_create_r(ipc_cap_object_t *ico){
	cap_t *c = take_table_cap(system.rcaps, remote_cap_t);
	if(c != NULL){
		c->info.ico = ico;
	}
	return c;
}

cap_table_t *cap_create_table(void){
	cap_table_t *t = virt_malloc(sizeof(cap_table_t));
	if(t == NULL){
		return NULL;
	}
	t->table = NULL;
	t->size = 0;
	t->dropped = NULL;
	if(!expand_table(t)){
		virt_free((pointer)t);
		return NULL;
	}
	return t;
}

void cap_free_table(cap_table_t *t){
	virt_free((pointer)t->table);
	virt_free((pointer)t);
}

static bool cap_in_table(cap_table_t *t, cap_id cap){
	if(cap.split.index >= t->size){
		return false;
	}
	cap_t *c = &t->table[cap.split.index];
	return c->id.id == cap.id && c->kernel.type != free_cap_t && c->kernel.type != dead_cap_t;
}

bool cap_check(cap_id cap, int type){
	cap_table_t *t = running_proc()->caps;
	if(!cap_in_table(t, cap)){
		return false;
	}
	const enum cap_type is = t->table[cap.split.index].kernel.type;
	if(is == control_cap_t){
		return false;
	}
	return type == any_cap_t || (int)is == type || (type == process_cap_t && is == far_process_cap_t);
}

ipc_cap_object_t *cap_find_r(cap_id cap){
	return cap_in_table(system.rcaps, cap) ? system.rcaps->table[cap.split.index].info.ico : NULL;
}

ipc_cap_object_t *cap_far_process(cap_id cap){
	return cap_check(cap, far_process_cap_t) ? running_proc()->caps->table[cap.split.index].info.ico : NULL;
}

// Put a cap back in its table's free list
static void free_cap(cap_table_t *t, cap_id cap){
	cap_t *c = &t->table[cap.split.index];
	if(c->id.split.version >= 0xFFE){
		// its versions are used up: someone could still have an old id
		c->kernel.type = dead_cap_t;
		return;
	}
	c->kernel.type = free_cap_t;
	c->info.free.next = t->first_free_cap;
	t->first_free_cap.id = 0;
	t->first_free_cap.split.index = cap.split.index;
}

void cap_delete_r(cap_id cap){
	free_cap(system.rcaps, cap);
}

void cap_free(process_t *p, cap_id cap){
	free_cap(p->caps, cap);
}

static void cap_delete(process_t *p, cap_id cap){
	cap_table_t *t = p->caps;
	cap_t *c = &t->table[cap.split.index];
	const enum cap_type type = c->kernel.type;
	if((type == ipc_cap_t || type == far_process_cap_t || type == control_cap_t) && c->info.ico != NULL){
		ipc_mesg_t *im = ipc_object_close(c->info.ico, ipc_object_end(c->info.ico, p, c->id));
		if(im != NULL){
			ipc_mesg_t *last = im;
			while(last->next != NULL){
				last = last->next;
			}
			last->next = t->dropped;
			t->dropped = im;
		}
	}
	if(c->kernel.type == ipmm_cap_t && c->info.imo != NULL){
		ipmm_object_close(c->info.imo, p, c->id);
	}
	if(c->kernel.type == process_cap_t && c->info.process != NULL){
		process_unuse(c->info.process);
	}
	if(type == control_cap_t){
		process_unuse(p); // (see recv_process)
	}
	free_cap(t, cap);
}

// Delete a cap, and the caps in the messages that were waiting for it: nobody
// will know their ids now. (Each one can add more messages)
static void delete_caps(process_t *p, cap_id cap){
	cap_table_t *t = p->caps;
	cap_delete(p, cap);
	ipc_wake(p); // (a thread could be waiting for it)
	while(t->dropped != NULL){
		ipc_mesg_t *im = t->dropped;
		t->dropped = im->next;
		for(size_t i = im->cdone; i < im->clen; i++){
			if(cap_in_table(t, im->caps[i])){
				cap_delete(p, im->caps[i]);
			}
		}
		virt_free((pointer)im);
	}
}

void cap_end_control(ipc_cap_object_t *ico){
	if(ico->link[1].machine != BADHOST){
		cap_delete_r(ico->cap[1]);
		ico->link[1].machine = BADHOST;
	}
	cap_delete(ico->proc[0], ico->cap[0]);
}

// The process that a cap can give things to (its own, or an IPC cap's other end)
static process_t *cap_target(cap_id cap){
	cap_t *c = &running_proc()->caps->table[cap.split.index];
	if(c->kernel.type == process_cap_t){
		return c->info.process;
	}
	if(c->kernel.type == ipc_cap_t){
		// (NULL if it's gone, or on another machine)
		return c->info.ico->proc[!ipc_object_end(c->info.ico, running_proc(), c->id)];
	}
	if(c->kernel.type == ipmm_cap_t){
		ipmm_cap_object_t *imo = c->info.imo;
		return (imo->proc[0] == running_proc() && imo->cap[0].id == c->id.id) ? imo->proc[1] : imo->proc[0];
	}
	if(c->kernel.type == far_process_cap_t){
		return NULL; // (see remote_target)
	}
	debug_printf("CAP: can't use type %i to give things to\n", c->kernel.type);
	return NULL;
}

// The connection of a cap whose other end (or process) is on another machine, and which end that is.
// (NULL: it isn't one)
static ipc_cap_object_t *remote_target(cap_id cap, int *side){
	if(!cap_check(cap, ipc_cap_t) && !cap_check(cap, far_process_cap_t)){
		return NULL;
	}
	ipc_cap_object_t *ico = running_proc()->caps->table[cap.split.index].info.ico;
	*side = !ipc_object_end(ico, running_proc(), cap);
	return (ico->link[*side].machine != BADHOST && ico != system.net) ? ico : NULL;
}

// The same as cap_create_us, for when the other end is on another machine: its kernel makes
// that end, and we wait for it to say what it's called (then thread->again is set)
static bool create_remote(cap_id cap, cap_id *caps){
	process_t *p = running_proc();
	thread_t *t = running_thread();
	const bool again = (t->making.id != 0);
	if(again && cap_check(t->making, ipc_cap_t)){
		ipc_cap_object_t *ico = p->caps->table[t->making.split.index].info.ico;
		if(ico->made.id != 0){
			caps[0] = t->making;
			caps[1] = ico->made;
			ico->told[0] = false;
			t->making.id = 0;
			return true;
		}else if(!ipc_object_gone(ico, 1)){
			return net_wait();
		}
		delete_caps(p, t->making);
	}
	t->making.id = 0;
	// (if that end had just gone to a third machine, or come here, it's worth asking again. Once)
	int side;
	ipc_cap_object_t *to = remote_target(cap, &side);
	if(to == NULL || (again && t->making_again)){
		return false;
	}
	t->making_again = again;
	ipc_cap_object_t *ico = net_new_link(to->link[side].machine, (cap_id){ 0 });
	if(ico == NULL || (t->making = cap_give_end(ico, 0, p, ipc_cap_t)).id == 0){
		return false;
	}
	ico->told[0] = true; // (if it doesn't work, nobody but us needs to know)
	net_send_create(to, side, ico, 1);
	return net_wait();
}

// Is this for a process that's being moved ? (Then nothing can be given to it until it has been)
static bool is_held(cap_id cap){
	const cap_t *c = &running_proc()->caps->table[cap.split.index];
	if(cap_check(cap, ipc_cap_t) || cap_far_process(cap) != NULL){
		return c->info.ico->held[!ipc_object_end(c->info.ico, running_proc(), cap)];
	}
	return cap_check(cap, process_cap_t) && c->info.process->frozen;
}

// Make an IPC or IPMM cap for us, and its other end for them. caps is a
// cap_id[2]: ours, then theirs. (If cap is 0, both ends are for us)
bool cap_create_us( cap_id cap , pointer caps , enum cap_type type , size_t size ){
	if(type != ipc_cap_t && type != ipmm_cap_t){
		debug_printf("Cannot create cap of this type\n");
		return false;
	}
	if(is_held(cap)){
		return net_wait();
	}
	while(grab_lock(&system.p_lock)) ;
	int side;
	if(type == ipc_cap_t && (running_thread()->making.id != 0 || remote_target(cap, &side) != NULL)){
		const bool created = create_remote(cap, (cap_id *)caps);
		if(created || running_thread()->again || !cap_check(cap, any_cap_t) || remote_target(cap, &side) != NULL){
			release_lock(&system.p_lock);
			return created;
		}
	}
	process_t *proc[2] = { running_proc(), (cap.id == 0) ? running_proc() : cap_target(cap) };
	cap_id ids[2];
	ipc_cap_object_t *ico = NULL;
	ipmm_cap_object_t *imo = NULL;
	int made;
	for(made = 0; made < 2; made++){
		cap_t *c = cap_create_p(proc[made], type);
		if(c == NULL){
			break;
		}
		ids[made] = c->id;
	}
	if(made == 2 && type == ipc_cap_t){
		ico = ipc_object_create(ids, proc);
	}else if(made == 2){
		imo = ipmm_object_create(ids, proc, size);
	}
	bool passed = (ico != NULL || imo != NULL);
	// (not until now, as making a cap can move the table)
	for(int i = 0; i < made; i++){
		cap_t *c = &proc[i]->caps->table[ids[i].split.index];
		if(!passed){
			cap_delete(proc[i], ids[i]);
		}else if(type == ipc_cap_t){
			c->info.ico = ico;
		}else{
			c->info.imo = imo;
		}
	}
	release_lock(&system.p_lock);
	if(!passed){
		return false;
	}
	((cap_id *)caps)[0] = ids[0];
	((cap_id *)caps)[1] = ids[1];
	return true;
}

// Is a thread waiting for something that it's asked a process on another machine for ?
static bool is_asking(const ipc_cap_object_t *ico){
	return ico->asker != NULL || ico->asks != ico->answers;
}

// Give one of our caps away. Returns the id it has there: ours is gone
cap_id cap_move( cap_id cap_donate , cap_id cap_to ){
	cap_id none = { 0 };
	while(grab_lock(&system.p_lock)) ;
	process_t *to = cap_target(cap_to);
	// (a copy, as cap_create_p can move the table)
	cap_t moving = running_proc()->caps->table[cap_donate.split.index];
	const bool is_end = (moving.kernel.type == ipc_cap_t || moving.kernel.type == far_process_cap_t);
	if(moving.kernel.type != process_cap_t && !is_end){
		debug_printf("cap_move: CANT MOVE TYPE %i yet\n", moving.kernel.type);
		release_lock(&system.p_lock);
		return none;
	}
	if(moving.kernel.type == far_process_cap_t && is_asking(moving.info.ico)){
		debug_printf("cap_move: IT'S BEING USED\n");
		release_lock(&system.p_lock);
		return none;
	}
	if(is_end && ipc_object_has_caps(moving.info.ico, ipc_object_end(moving.info.ico, running_proc(), cap_donate))){
		// they're ours, so whoever gets it couldn't use them
		debug_printf("cap_move: RECEIVE THE CAPS WAITING FOR IT first\n");
		release_lock(&system.p_lock);
		return none;
	}
	cap_t *new = cap_create_p(to, moving.kernel.type);
	if(new == NULL){
		release_lock(&system.p_lock);
		return none;
	}
	cap_id new_id = new->id;
	new->info = moving.info;
	if(is_end){
		// it's still the same end, with what's waiting for it
		ipc_cap_object_t *ico = moving.info.ico;
		while(grab_lock(&ico->lock)) ;
		int side = ipc_object_end(ico, running_proc(), cap_donate);
		ico->proc[side] = to;
		ico->cap[side] = new_id;
		release_lock(&ico->lock);
		// whoever's waiting for it can't get anything now, and there can be messages for 'to'
		ipc_wake(running_proc());
		ipc_wake(to);
	}
	running_proc()->caps->table[cap_donate.split.index].info.process = NULL; // (it's theirs now)
	cap_delete(running_proc(), cap_donate);
	release_lock(&system.p_lock);
	return new_id;
}

// (nobody has this end now, so it can't have been told that the other one's gone)
cap_id cap_give_end(ipc_cap_object_t *ico, int side, process_t *p, enum cap_type type){
	cap_t *c = cap_create_p(p, type);
	if(c == NULL){
		ipc_mesgs_free(ipc_object_close(ico, side));
		return (cap_id){ 0 };
	}
	c->info.ico = ico;
	ico->proc[side] = p;
	ico->cap[side] = c->id;
	ico->told[side] = false;
	if(ico->mesgs[side] != NULL){
		ipc_wake(p);
	}
	return c->id;
}

cap_id cap_give_process(ipc_cap_object_t *ico, int side, process_t *p){
	if(!ico->control){
		return cap_give_end(ico, side, p, far_process_cap_t);
	}
	// (the process is here)
	cap_id id = { 0 };
	cap_t *c = cap_create_p(p, process_cap_t);
	if(c != NULL){
		id = c->id;
		c->info.process = ico->proc[0];
		process_use(c->info.process);
	}
	cap_end_control(ico);
	return id;
}

// A cap for a process here is going to another machine, which gets the end of a new connection to it
static bool send_process(process_t *p, net_id machine, net_end_t *moved){
	ipc_cap_object_t *ico = ipc_object_create((cap_id[2]){ { 0 }, { 0 } }, (process_t *[2]){ NULL, NULL });
	if(ico == NULL){
		return false;
	}
	ico->process = true;
	if(!p->dead){ // (or its end's gone already, which they're told: see net_send_waiting)
		if(cap_give_end(ico, 0, p, control_cap_t).id == 0){
			return false;
		}
		process_use(p); // (for that)
		ico->control = true;
	}
	if(net_send_end(ico, 1, machine, moved)){
		return true;
	}
	if(ico->control){
		cap_end_control(ico);
	}else{
		virt_free((pointer)ico);
	}
	return false;
}

bool cap_send_end(cap_id cap, net_id machine, net_end_t *moved){
	process_t *p = running_proc();
	bool sent = false;
	while(grab_lock(&system.p_lock)) ;
	*moved = (net_end_t){ .from = { 0 } };
	cap_t *c = &p->caps->table[cap.split.index];
	if(cap_check(cap, process_cap_t) && c->kernel.type == process_cap_t){
		sent = send_process(c->info.process, machine, moved);
		if(sent){
			cap_delete(p, cap);
		}
	}else if(!cap_check(cap, ipc_cap_t) && !cap_check(cap, far_process_cap_t)){
		debug_printf("CAP: can't send cap 0x%x to another machine\n", cap.id);
	}else{
		ipc_cap_object_t *ico = c->info.ico;
		const int side = ipc_object_end(ico, p, cap);
		if(ico == system.net || ipc_object_has_caps(ico, side) || is_asking(ico)){ // (see cap_move)
			debug_printf("CAP: can't send cap 0x%x yet\n", cap.id);
		}else if(net_send_end(ico, side, machine, moved)){
			c->info.ico = NULL; // (it's theirs now)
			cap_delete(p, cap);
			ipc_wake(p); // (whoever's waiting for it can't get anything now)
			sent = true;
		}
	}
	release_lock(&system.p_lock);
	return sent;
}

// (an IPC cap's other end is told, once it's received what we sent: see ipc_recv)
bool cap_destroy( cap_id cap ){
	while(grab_lock(&system.p_lock)) ;
	delete_caps(running_proc(), cap);
	release_lock(&system.p_lock);
	return true;
}

void cap_delete_all(process_t *p){
	for(u32 i = 0; i < p->caps->size; i++){ // (it doesn't get any more, so it isn't moved)
		if(cap_in_table(p->caps, p->caps->table[i].id)){
			delete_caps(p, p->caps->table[i].id);
		}
	}
}

// (only the thread's own process can have caps for it)
void cap_delete_thread(process_t *p, thread_t *t){
	if(t->making.id != 0 && cap_in_table(p->caps, t->making)){
		delete_caps(p, t->making);
	}
	net_forget_thread(p, t);
	for(u32 i = 0; i < p->caps->size; i++){
		cap_t *c = &p->caps->table[i];
		if(c->kernel.type == thread_cap_t && c->info.thread == t){
			atomic_sub(&c->k_ref_count, 1);
			cap_delete(p, c->id);
		}
	}
}

// Moving a process: all of its caps go, and they have the same ids there

void cap_save_all(const process_t *p, cap_saved_t *to){
	for(u32 i = 0; i < p->caps->size; i++){
		const cap_t *c = &p->caps->table[i];
		to[i] = (cap_saved_t){ .id = c->id, .type = c->kernel.type, .told = c->told };
		if(c->kernel.type == free_cap_t){
			to[i].info.next = c->info.free.next;
		}else if(c->kernel.type != dead_cap_t){
			to[i].info.object = c->info.ico; // (or any of the others)
		}
	}
}

static thread_t *find_thread(const process_t *p, cap_id id){
	for(size_t i = 0; i < p->rtc; i++){
		if(p->thread[i]->id.id == id.id){
			return p->thread[i];
		}
	}
	return NULL;
}

bool cap_load_all(process_t *p, const cap_saved_t *from, u32 size, cap_id first_free){
	while(p->caps->size < size){ // (it's a page bigger each time, as the other one was)
		if(!expand_table(p->caps)){
			return false;
		}
	}
	for(u32 i = 0; i < size; i++){
		cap_t *c = &p->caps->table[i];
		c->id = from[i].id;
		c->kernel.type = from[i].type;
		c->told = from[i].told;
		if(from[i].type == free_cap_t){
			c->info.free.next = from[i].info.next;
		}else if(from[i].type == thread_cap_t){
			c->info.thread = find_thread(p, from[i].id);
			atomic_inc(&c->k_ref_count);
		}else{
			c->info.ico = from[i].info.object;
		}
	}
	p->caps->first_free_cap = first_free;
	return true;
}

void cap_forget_all(process_t *p){
	for(u32 i = 0; i < p->caps->size; i++){
		p->caps->table[i].kernel.type = dead_cap_t;
	}
}

// (with system.p_lock)
void cap_take_all(process_t *to, process_t *from){
	for(u32 i = 0; i < from->caps->size; i++){
		const cap_t *c = &from->caps->table[i];
		const enum cap_type type = c->kernel.type;
		if(type == ipc_cap_t || type == far_process_cap_t || type == control_cap_t){
			c->info.ico->proc[ipc_object_end(c->info.ico, from, c->id)] = to;
		}
		if(type == control_cap_t){
			from->users--;
			process_use(to);
		}
	}
	cap_forget_all(from);
	// Whoever has a cap for the process (which can be itself) has one for the new one now
	for(u32 i = 0; i < system.process_count; i++){
		const cap_table_t *t = process_at(i)->caps;
		for(u32 j = 0; j < t->size; j++){
			if(t->table[j].kernel.type == process_cap_t && t->table[j].info.process == from){
				t->table[j].info.process = to;
				from->users--;
				process_use(to);
			}
		}
	}
}
