//              ---- ipc.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Everything that's sent has the next number, so that whoever waits for any message gets
// the oldest. What someone's told before they talk to you is always before what they say
static u32 next_order(void){
	return __atomic_add_fetch(&system.ipc_order, 1, __ATOMIC_RELAXED);
}

ipc_cap_object_t *ipc_object_create( cap_id caps[2] , process_t *proc[2] ){
	ipc_cap_object_t *ico = virt_malloc(sizeof(ipc_cap_object_t));
	if(ico == NULL){
		return NULL;
	}
	memset(ico, 0, sizeof(ipc_cap_object_t)); // (there's nothing in it yet)
	ico->lock = initial_lock;
	for(int i = 0; i < 2; i++){
		ico->proc[i] = proc[i];
		ico->cap[i] = caps[i];
		ico->link[i] = (net_link_t){ .machine = BADHOST }; // (see net/link.c)
	}
	return ico;
}

void ipc_wake( process_t *p ){
	wake_threads(&p->ipc_queue);
}

int ipc_object_end( ipc_cap_object_t *ico , const process_t *p , cap_id cap ){
	for(int i = 0; i < 2; i++){
		// (the ids alone can be the same, in two processes)
		if(ico->proc[i] == p && ico->cap[i].id == cap.id){
			return i;
		}
	}
	return -1;
}

static size_t mesg_size(size_t size, size_t caps){
	return sizeof(ipc_mesg_t) + ((size + 3) & ~3) + caps * sizeof(cap_id);
}

ipc_mesg_t *ipc_mesg_create( size_t size , size_t caps ){
	ipc_mesg_t *im = virt_malloc(mesg_size(size, caps));
	if(im != NULL){
		im->len = size;
		im->clen = caps;
		im->done = im->cdone = 0;
		im->next = NULL;
		im->sent = false;
		im->caps = (cap_id *)&im->data[(size + 3) & ~3];
	}
	return im;
}

void ipc_mesgs_free( ipc_mesg_t *im ){
	while(im != NULL){
		ipc_mesg_t *next = im->next;
		virt_free((pointer)im);
		im = next;
	}
}

bool ipc_object_gone( const ipc_cap_object_t *ico , int side ){
	return ico->proc[side] == NULL && ico->link[side].machine == BADHOST;
}

void ipc_object_add( ipc_cap_object_t *ico , int side , ipc_mesg_t *im ){
	ipc_mesg_t **last = &ico->mesgs[side];
	while(*last != NULL){
		last = &(*last)->next;
	}
	im->order = next_order();
	*last = im;
	ico->waiting[side] += mesg_size(im->len, im->clen);
	if(ico->proc[side] != NULL){
		ipc_wake(ico->proc[side]);
	}
}

ipc_mesg_t *ipc_object_take( ipc_cap_object_t *ico , int side ){
	ipc_mesg_t *im = ico->mesgs[side];
	if(im != NULL){
		ico->mesgs[side] = im->next;
		ico->waiting[side] -= mesg_size(im->len, im->clen);
	}
	return im;
}

bool ipc_object_has_caps( ipc_cap_object_t *ico , int side ){
	bool has = false;
	while(grab_lock(&ico->lock)) ;
	for(ipc_mesg_t *im = ico->mesgs[side]; im != NULL; im = im->next){
		if(im->cdone < im->clen){
			has = true;
		}
	}
	release_lock(&ico->lock);
	return has;
}

// (with system.p_lock)
ipc_mesg_t *ipc_object_close( ipc_cap_object_t *ico , int side ){
	while(grab_lock(&ico->lock)) ;
	ipc_mesg_t *waiting = ico->mesgs[side]; // (what it sent can still be received)
	ico->mesgs[side] = NULL;
	ico->waiting[side] = 0;
	ico->proc[side] = NULL;
	if(ico->link[side].machine != BADHOST && ico->link[side].machine != NET_KERNEL){
		cap_delete_r(ico->cap[side]);
	}
	ico->link[side].machine = BADHOST;
	ico->held[side] = false; // (nobody's going to release it)
	ico->gone_order = next_order();
	release_lock(&ico->lock);
	if(ico == system.net){
		net_lost();
	}else if(ico->link[!side].machine != BADHOST && ico->held[!side]){
		ico->late_close = true; // (what's waiting for it goes first. See net_release)
		return waiting;
	}else if(ico->link[!side].machine != BADHOST){
		net_send_close(ico, !side);
		cap_delete_r(ico->cap[!side]);
	}
	if(ico->proc[!side] == NULL){
		// (what's waiting for that end is only there if it's on another machine, which has it)
		ipc_mesgs_free(ico->mesgs[!side]);
		virt_free((pointer)ico);
	}else{
		ipc_wake(ico->proc[!side]);
	}
	return waiting;
}

// The object of one of our IPC caps, locked, and which end we are. NULL if it
// isn't a cap for this
static ipc_cap_object_t *ipc_grab_object(cap_id cap, int *me){
	process_t *p = running_proc();
	ipc_cap_object_t *ico = NULL;
	while(grab_lock(&system.p_lock)) ;
	if(cap.split.index < p->caps->size){
		cap_t *c = &p->caps->table[cap.split.index];
		if(c->kernel.type == ipc_cap_t && c->id.id == cap.id){
			ico = c->info.ico;
			while(grab_lock(&ico->lock)) ;
			*me = ipc_object_end(ico, p, cap);
		}
	}
	release_lock(&system.p_lock);
	return ico;
}

// Can this message be sent ? (with the object locked)
static bool can_send(ipc_cap_object_t *ico, int other, size_t needed){
	if(ipc_object_gone(ico, other) || ico->link[other].machine == NET_KERNEL){
		debug_printf("OTHER END IS GONE\n");
		return false;
	}
	if(needed > IPC_SIZE - ico->waiting[other]){
		debug_printf("OTHER END CANT HANDLE THIS\n"); // its not gonna fit
		return false;
	}
	return true;
}

static bool is_end(const cap_t *c){
	return c->kernel.type == ipc_cap_t || c->kernel.type == far_process_cap_t;
}

bool ipc_is_held( cap_id cap , const cap_id *transfer , size_t transfer_max ){
	process_t *p = running_proc();
	bool held = false;
	while(grab_lock(&system.p_lock)) ;
	if(cap_check(cap, ipc_cap_t)){
		ipc_cap_object_t *ico = p->caps->table[cap.split.index].info.ico;
		held = transfer_max > 0 && ico->held[!ipc_object_end(ico, p, cap)];
	}
	for(size_t i = 0; i < transfer_max && !held; i++){
		if(cap_check(transfer[i], any_cap_t)){
			const cap_t *c = &p->caps->table[transfer[i].split.index];
			held = is_end(c) ? (c->info.ico->held[0] || c->info.ico->held[1] || net_hold_unanswered(c->info.ico))
				: (c->kernel.type == process_cap_t && c->info.process->frozen);
		}
	}
	release_lock(&system.p_lock);
	return held;
}

// The caps are moved to the other end's process as it's sent (a cap that can't
// be is 0 in the message)
bool ipc_reply( cap_id cap , pointer message , size_t size , cap_id *transfer , size_t transfer_max ){
	int me;
	if(size == 0 || size > IPC_SIZE || transfer_max > IPC_SIZE / sizeof(cap_id)){
		return false;
	}
	for(size_t i = 0; i < transfer_max; i++){
		if(transfer[i].id == cap.id || !cap_check(transfer[i], any_cap_t)){
			debug_printf("CANT SEND CAP 0x%x\n", transfer[i].id);
			return false;
		}
	}
	if(ipc_is_held(cap, transfer, transfer_max)){
		return net_wait(); // (nothing's been sent yet. It isn't long)
	}
	ipc_mesg_t *im = ipc_mesg_create(size, transfer_max);
	if(im == NULL){
		return false;
	}
	memcpy(im->data, (void *)message, size);
	
	ipc_cap_object_t *ico = ipc_grab_object(cap, &me);
	if(ico == NULL){
		debug_printf("CAP IS WRONG TYPE or VERSION\n");
		virt_free((pointer)im);
		return false; // this isnt a valid cap for this op
	}
	bool ret = can_send(ico, !me, mesg_size(size, transfer_max));
	const net_id machine = ico->link[!me].machine;
	net_end_t *ends = NULL; // (what the caps are, if they're going to another machine)
	if(ret && transfer_max > 0 && machine != BADHOST){
		ends = virt_malloc(transfer_max * sizeof(net_end_t));
		ret = (ends != NULL);
	}
	if(ret && transfer_max > 0){
		release_lock(&ico->lock); // (cap_move needs it)
		for(size_t i = 0; i < transfer_max; i++){
			if(ends != NULL){
				im->caps[i].id = cap_send_end(transfer[i], machine, &ends[i]) ? ends[i].from.id : 0;
			}else{
				im->caps[i] = cap_move(transfer[i], cap);
			}
		}
		// (nothing else can have run meanwhile, so it's still there)
		ico = ipc_grab_object(cap, &me);
	}
	if(ret){
		ipc_object_add(ico, !me, im);
		if(machine != BADHOST && !ico->held[!me]){
			net_send_mesg(ico, !me, im, ends);
		}
	}else{
		virt_free((pointer)im);
	}
	release_lock(&ico->lock);
	if(ends != NULL){
		while(grab_lock(&system.p_lock)) ;
		net_send_waiting(ends, transfer_max);
		release_lock(&system.p_lock);
		virt_free((pointer)ends);
	}
	return ret;
}

// Is there something to receive at this end ? The last thing is that the other's gone,
// which whoever waits for any message is told once
static bool has_news(const ipc_cap_object_t *ico, int me){
	return ico->mesgs[me] != NULL || (ipc_object_gone(ico, !me) && !ico->told[me]);
}

void ipc_process_ended( process_t *p ){
	p->ended = true;
	p->ended_order = next_order();
	// (anything can have a cap for it, and this doesn't happen often. Those that don't look again, and wait)
	for(u32 i = 0; i < system.process_count; i++){
		ipc_wake(process_at(i));
	}
}

// (with system.p_lock) Has the process that this cap is for ended ? order is when we found out
static bool process_ended(const cap_t *c, u32 *order){
	if(c->kernel.type == far_process_cap_t){
		const ipc_cap_object_t *ico = c->info.ico;
		*order = ico->gone_order;
		return ipc_object_gone(ico, !ipc_object_end((ipc_cap_object_t *)ico, running_proc(), c->id));
	}
	if(c->kernel.type != process_cap_t || c->info.process == NULL){
		return false;
	}
	*order = c->info.process->ended_order;
	return c->info.process->ended;
}

// Do they know ?
static bool *process_told(cap_t *c){
	return (c->kernel.type == process_cap_t) ? &c->told : &c->info.ico->told[ipc_object_end(c->info.ico, running_proc(), c->id)];
}

// The same for a cap that could be anything. told: they do now. can_wait is set if it hasn't, but could
static bool check_process(cap_id cap, bool told, bool *can_wait){
	bool ended = false;
	while(grab_lock(&system.p_lock)) ;
	if(cap_check(cap, process_cap_t)){
		cap_t *c = &running_proc()->caps->table[cap.split.index];
		u32 order;
		ended = process_ended(c, &order);
		if(!ended) *can_wait = true;
		if(ended && told) *process_told(c) = true;
	}
	release_lock(&system.p_lock);
	return ended;
}

// The one of our caps that has the oldest thing to receive, or 0
static cap_id ipc_find_data(void){
	process_t *p = running_proc();
	cap_id found = { 0 };
	while(grab_lock(&system.p_lock)) ;
	u32 oldest = 0;
	for(u32 i = 0; i < p->caps->size; i++){
		cap_t *c = &p->caps->table[i];
		u32 ended;
		if(process_ended(c, &ended) && !*process_told(c) && (found.id == 0 || (int)(ended - oldest) < 0)){
			found = c->id;
			oldest = ended;
		}
		if(c->kernel.type != ipc_cap_t){
			continue;
		}
		ipc_cap_object_t *ico = c->info.ico;
		while(grab_lock(&ico->lock)) ; // (another thread could be receiving it)
		int me = ipc_object_end(ico, p, c->id);
		if(has_news(ico, me)){
			u32 order = (ico->mesgs[me] != NULL) ? ico->mesgs[me]->order : ico->gone_order;
			if(found.id == 0 || (int)(order - oldest) < 0){ // (they can go around)
				found = c->id;
				oldest = order;
			}
		}
		release_lock(&ico->lock);
	}
	release_lock(&system.p_lock);
	return found;
}

// Receives (what's left of) one message. If there's no room for all of its data,
// the rest is for the next time. Once all of that is received the message is
// gone, and so are any caps that there was no room for. The end of 'transfer' is
// filled with 0s. If there isn't one (and there still can be), and block is set, the
// thread waits
size_t ipc_recv( cap_id *c , pointer message , size_t size , cap_id *transfer , size_t transfer_max , bool block ){
	size_t len = 0, clen = 0;
	int me;
	bool found = false;
	ipc_mesg_t *finished = NULL;
	cap_id cap = *c;
	if(cap.id == 0){ // lets look for ANY data we can recv
		cap = ipc_find_data();
	}
	bool can_wait = (c->id == 0); // (another end could still appear)
	ipc_cap_object_t *ico = ipc_grab_object(cap, &me);
	if(ico != NULL){
		if(!ipc_object_gone(ico, !me)){
			can_wait = true;
		}
		ipc_mesg_t *im = ico->mesgs[me];
		if(im != NULL){
			found = true;
			len = (size > im->len - im->done) ? im->len - im->done : size;
			memcpy((void *)message, &im->data[im->done], len);
			im->done += len;
			clen = (transfer_max > im->clen - im->cdone) ? im->clen - im->cdone : transfer_max;
			memcpy(transfer, &im->caps[im->cdone], clen * sizeof(cap_id));
			im->cdone += clen;
			if(im->done == im->len){
				finished = ipc_object_take(ico, me);
				if(ico->link[!me].machine != BADHOST || ico->held[!me]){
					net_send_received(ico, !me); // (there's room for more)
				}
			}
		}else if(c->id == 0){ // it's from this cap, but there's no message: the other end's gone
			ico->told[me] = true;
			found = true;
		}
		release_lock(&ico->lock);
	}else if(check_process(cap, c->id == 0, &can_wait)){ // (there's no message, as if an end was gone)
		found = true;
	}
	if(finished != NULL){
		for(size_t i = finished->cdone; i < finished->clen; i++){
			if(cap_check(finished->caps[i], any_cap_t)){
				cap_destroy(finished->caps[i]);
			}
		}
		virt_free((pointer)finished);
	}
	for(; clen < transfer_max; clen++){
		transfer[clen].id = 0;
	}
	if(found){
		*c = cap;
	}else if(block && can_wait){
		running_thread()->again = true;
		wait_on(&running_proc()->ipc_queue);
	}
	return len;
}

// Send a message (unless we've done that already, and were waiting for the answer),
// and get the answer in its place
size_t ipc_send( cap_id cap , pointer message , size_t size , cap_id *transfer , size_t transfer_max , bool again ){
	thread_t *t = running_thread();
	if(!again || t->unsent){
		const bool sent = ipc_reply(cap, message, size, transfer, transfer_max);
		t->unsent = t->again; // (it has to wait before it can be)
		if(!sent){
			return 0;
		}
	}
	return ipc_recv(&cap, message, size, transfer, transfer_max, true);
}
