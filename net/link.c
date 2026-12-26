//              ---- link.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// IPC connections between machines. Each machine has an ipc_cap_object_t for it, where the end that's
// on the other machine has a link instead of a process, and a cap in system.rcaps, whose id is
// what the other kernel calls it by.
//
// If one of our ends goes to another machine, but its other end isn't here, both of the ends here
// are links: we pass on what comes from each of them to the other one. (When it goes to where its
// other end is, that machine joins them up, and then doesn't need us: see take_end)
//
// What the kernels say to each other always gets there, and in order (or the machine counts as
// gone): "cluster" does that. So what's sent is always in the state that the other one is in by
// then, other than for connections that it's closed meanwhile.
//
// (All of this is with system.p_lock)

void send_frame(net_id machine, const net_frame_t *f, const net_end_t *ends, const void *data){
	if(system.net == NULL || system.net->link[1].machine != NET_KERNEL || machine == NET_KERNEL){
		return; // (all of the other machines are about to be gone)
	}
	const size_t ends_size = f->count * sizeof(net_end_t);
	ipc_mesg_t *im = ipc_mesg_create(sizeof(net_id) + sizeof(net_frame_t) + ends_size + f->size, 0);
	if(im == NULL){
		// nothing can be left out, so this is the end of it: the program that connects us is
		// told that we've gone, and once it has too, net_lost does the rest
		debug_printf("NET: there's no memory, so there's no network\n");
		system.net->link[1].machine = BADHOST;
		system.net->gone_order = system.ipc_order;
		ipc_wake(system.net->proc[0]);
		return;
	}
	u8 *to = im->data;
	*(net_id *)to = machine;
	to += sizeof(net_id);
	*(net_frame_t *)to = *f;
	to += sizeof(net_frame_t);
	if(ends_size > 0){
		memcpy(to, ends, ends_size);
	}
	if(f->size > 0){
		memcpy(to + ends_size, data, f->size);
	}
	ipc_object_add(system.net, 0, im);
}

void send_about(ipc_cap_object_t *ico, int side, net_frame_t f, const net_end_t *ends, const void *data){
	const net_link_t *link = &ico->link[side];
	if(link->cid.id == FIRST_LINK){
		f.from.id = FIRST_LINK;
	}else{
		f.to = link->cid;
		f.from = ico->cap[side];
	}
	send_frame(link->machine, &f, ends, data);
}

void net_send_mesg(ipc_cap_object_t *ico, int side, ipc_mesg_t *im, const net_end_t *ends){
	im->sent = true;
	send_about(ico, side, (net_frame_t){ .type = net_frame_mesg, .info = im->done,
		.count = (ends != NULL) ? im->clen : 0, .size = im->len }, ends, im->data);
}

void net_send_received(ipc_cap_object_t *ico, int side){
	if(ico->held[side]){
		ico->late_received[side]++;
		return;
	}
	send_about(ico, side, (net_frame_t){ .type = net_frame_received }, NULL, NULL);
}

void net_send_close(ipc_cap_object_t *ico, int side){
	send_about(ico, side, (net_frame_t){ .type = net_frame_close }, NULL, NULL);
}

void net_send_create(ipc_cap_object_t *to, int side, ipc_cap_object_t *ico, int new_side){
	send_about(to, side, (net_frame_t){ .type = net_frame_create, .info = ico->cap[new_side].id }, NULL, NULL);
}

void refuse_end(net_id machine, cap_id from){
	if(from.id != 0){
		send_frame(machine, &(net_frame_t){ .type = net_frame_close, .to = from }, NULL, NULL);
	}
}

bool net_send_end(ipc_cap_object_t *ico, int side, net_id machine, net_end_t *moved){
	const cap_t *c = cap_create_r(ico);
	*moved = (net_end_t){ .from = { 0 } };
	if(c == NULL){
		return false;
	}
	moved->from = c->id;
	moved->process = ico->process;
	if(ico->link[!side].machine == machine){
		moved->other = ico->cap[!side];
	}
	if(ico->mesgs[side] != NULL){
		moved->waiting = true;
		moved->done = ico->mesgs[side]->done;
	}
	ico->proc[side] = NULL;
	ico->cap[side] = c->id;
	ico->link[side] = (net_link_t){ .machine = machine };
	return true;
}

void net_send_waiting(const net_end_t *ends, size_t count){
	for(size_t i = 0; i < count; i++){
		ipc_cap_object_t *ico = (ends[i].from.id != 0) ? cap_find_r(ends[i].from) : NULL;
		if(ico != NULL){
			const int side = (ico->cap[0].id == ends[i].from.id && ico->link[0].machine != BADHOST) ? 0 : 1;
			for(ipc_mesg_t *im = ico->mesgs[side]; im != NULL; im = im->next){
				net_send_mesg(ico, side, im, NULL); // (there aren't any caps in them)
			}
			if(ipc_object_gone(ico, !side)){ // (it went before this end did, so that machine doesn't know)
				ipc_mesgs_free(ipc_object_close(ico, !side));
			}
		}
	}
}

ipc_cap_object_t *find_link(net_id machine, cap_id to, cap_id from, int *side){
	if(to.id != 0){
		ipc_cap_object_t *ico = cap_find_r(to);
		for(*side = 0; ico != NULL && *side < 2; (*side)++){
			if(ico->link[*side].machine == machine && ico->cap[*side].id == to.id){
				return ico;
			}
		}
		return NULL;
	}
	// it doesn't know what we call it yet
	for(u32 i = 0; i < system.rcaps->size && from.id != 0; i++){
		const cap_t *c = &system.rcaps->table[i];
		for(*side = 0; c->kernel.type == remote_cap_t && *side < 2; (*side)++){
			const net_link_t *link = &c->info.ico->link[*side];
			if(link->machine == machine && link->cid.id == from.id){
				return c->info.ico;
			}
		}
	}
	return NULL;
}

ipc_cap_object_t *net_new_link(net_id machine, cap_id cid){
	ipc_cap_object_t *ico = ipc_object_create((cap_id[2]){ { 0 }, { 0 } }, (process_t *[2]){ NULL, NULL });
	const cap_t *c = (ico != NULL) ? cap_create_r(ico) : NULL;
	if(c == NULL){
		if(ico != NULL){
			virt_free((pointer)ico);
		}
		return NULL;
	}
	ico->cap[1] = c->id;
	ico->link[1] = (net_link_t){ .machine = machine, .cid = cid };
	return ico;
}

// Get the end that another machine sent. Nobody has it until it's put somewhere. (NULL: there's
// no memory for it)
static ipc_cap_object_t *take_end(net_id machine, const net_end_t *ends, size_t which, int *side){
	const net_end_t *e = &ends[which];
	if(e->from.id == 0){
		return NULL;
	}
	// Is its other end here ? Then this connection can be all here again. We have the messages that
	// haven't been received (unless they had caps in them, which they'd have there now),
	// so the sender can forget about it
	ipc_cap_object_t *ico = (e->other.id != 0) ? find_link(machine, (cap_id){ 0 }, e->other, side) : NULL;
	bool join = (ico != NULL && !ipc_object_has_caps(ico, *side));
	if(join && ico->link[!*side].machine == machine){
		join = false; // (the other end has gone there meanwhile)
	}
	for(size_t i = 0; i < which; i++){
		if(ends[i].from.id == e->other.id && ends[i].waiting){
			join = false; // (it's just come too, and its messages haven't)
		}
	}
	if(join){
		cap_delete_r(ico->cap[*side]);
		ico->link[*side] = (net_link_t){ .machine = BADHOST };
		net_hold_home(ico, *side);
		if(ico->mesgs[*side] != NULL && e->done < ico->mesgs[*side]->len){
			ico->mesgs[*side]->done = e->done;
		}
		refuse_end(machine, e->from);
		return ico;
	}
	*side = 0;
	ico = net_new_link(machine, e->from);
	if(ico == NULL){
		refuse_end(machine, e->from);
	}else{
		ico->process = e->process;
		send_about(ico, 1, (net_frame_t){ .type = net_frame_link }, NULL, NULL);
	}
	return ico;
}

// An end that's on another machine is gone
static void close_link(ipc_cap_object_t *ico, int side){
	if(ico->control){
		cap_end_control(ico);
	}else{
		ipc_mesgs_free(ipc_object_close(ico, side));
	}
}

// Put what take_end got in a process, or send it on to where that is. (0: it couldn't be)
static cap_id put_end(ipc_cap_object_t *ico, int side, process_t *p, net_id machine, net_end_t *moved){
	if(p != NULL){
		return ico->process ? cap_give_process(ico, side, p) : cap_give_end(ico, side, p, ipc_cap_t);
	}
	if(!net_send_end(ico, side, machine, moved)){
		close_link(ico, side);
	}
	return moved->from;
}

static bool recv_mesg(net_id machine, ipc_cap_object_t *ico, int to, const net_frame_t *f){
	const net_end_t *ends = (const net_end_t *)(f + 1);
	if(ico == NULL || ico->control || ipc_object_gone(ico, to)){
		// (it finds out, if it hasn't already. These would have gone with it)
		for(size_t i = 0; i < f->count; i++){
			refuse_end(machine, ends[i].from);
		}
		return true;
	}
	ipc_mesg_t *im = ipc_mesg_create(f->size, f->count);
	net_end_t *on = NULL; // (the same ones, if we're sending it on)
	if(im != NULL && ico->proc[to] == NULL && f->count > 0){
		on = virt_malloc(f->count * sizeof(net_end_t));
		if(on == NULL){
			virt_free((pointer)im);
			im = NULL;
		}
	}
	if(im == NULL){
		return false;
	}
	memcpy(im->data, &ends[f->count], f->size);
	im->done = f->info;
	for(size_t i = 0; i < f->count; i++){
		int side;
		net_end_t next = { .from = { 0 } };
		ipc_cap_object_t *moved = take_end(machine, ends, i, &side);
		im->caps[i].id = 0;
		if(moved != NULL){
			im->caps[i] = put_end(moved, side, ico->proc[to], ico->link[to].machine, &next);
		}
		if(on != NULL){
			next.waiting = next.waiting || ends[i].waiting;
			on[i] = next;
		}
	}
	ipc_object_add(ico, to, im);
	if(ico->proc[to] == NULL){
		net_send_mesg(ico, to, im, on);
		if(on != NULL){
			net_send_waiting(on, f->count);
			virt_free((pointer)on);
		}
	}
	return true;
}

static void recv_create(net_id machine, ipc_cap_object_t *ico, int to, const net_frame_t *f){
	const net_end_t moved = { .from = { f->info } };
	int side;
	net_end_t next;
	if(ico == NULL || ipc_object_gone(ico, to)){
		refuse_end(machine, moved.from);
		return;
	}
	ipc_cap_object_t *made = take_end(machine, &moved, 0, &side);
	if(made == NULL){
		return;
	}
	const cap_id cap = put_end(made, side, ico->proc[to], ico->link[to].machine, &next);
	if(cap.id == 0){
		return; // (it's been closed, which the sender hears)
	}
	if(ico->proc[to] != NULL){
		send_about(made, !side, (net_frame_t){ .type = net_frame_made, .info = cap.id }, NULL, NULL);
	}else{
		net_send_create(ico, to, made, side);
	}
}

static bool from_net_program(void){
	return system.net != NULL && system.net->proc[0] == running_proc();
}

bool net_recv(net_id machine, pointer data, size_t size){
	const net_frame_t *f = (const net_frame_t *)data;
	if(!from_net_program() || size < sizeof(net_frame_t) || f->size > ((f->type == net_frame_map) ? NET_MAP_MAX : (f->type >= net_frame_move_ask) ? NET_PAGES_MAX : IPC_SIZE)
			|| f->count > IPC_SIZE / sizeof(cap_id)
			|| size != sizeof(net_frame_t) + f->count * sizeof(net_end_t) + f->size){
		return false;
	}
	if(f->type >= net_frame_move_ask){
		return f->type <= net_frame_move_answer && f->count == 0 && net_move_recv(machine, f);
	}
	bool ok = true;
	int side;
	while(grab_lock(&system.p_lock)) ;
	ipc_cap_object_t *ico = find_link(machine, f->to, f->from, &side);
	if(f->type == net_frame_mesg){
		ok = (f->info < f->size) && recv_mesg(machine, ico, !side, f);
	}else if(f->type == net_frame_create){
		recv_create(machine, ico, !side, f);
	}else if(f->type == net_frame_process){
		recv_process(machine, f);
	}else if(f->type == net_frame_claim){
		recv_claim(machine, f);
	}else if(f->type == net_frame_result && ico == NULL){
		recv_result(f);
	}else if(ico == NULL){
		// (we've closed it, and it didn't know that yet)
	}else if(f->type == net_frame_received){
		ipc_mesg_t *im = ipc_object_take(ico, side);
		if(im != NULL){
			virt_free((pointer)im);
			if(ico->link[!side].machine != BADHOST){
				net_send_received(ico, !side);
			}
		}
	}else if(f->type == net_frame_close){
		close_link(ico, side);
	}else if(f->type == net_frame_link){
		ico->link[side].cid = f->from;
	}else if(f->type == net_frame_hold || f->type == net_frame_held || f->type == net_frame_release){
		recv_hold(ico, side, f);
	}else if(f->type == net_frame_made){
		if(ico->proc[!side] != NULL){
			ico->made.id = f->info;
			ico->answers += ico->process; // (or nobody counted: see create_remote)
			ipc_wake(ico->proc[!side]);
		}else{
			send_about(ico, !side, *f, NULL, NULL);
		}
	}else if(ico->process && f->count == 0 && ico->link[!side].machine != BADHOST){
		send_about(ico, !side, *f, NULL, f + 1); // (we had the cap once: the process isn't here)
	}else if(f->type == net_frame_result){
		recv_result(f);
	}else if(f->type == net_frame_please && ico->control){
		recv_please(ico, f);
	}else if(f->type == net_frame_map && ico->control){
		recv_map(ico, f);
	}else if(f->type == net_frame_start && ico->control){
		recv_start(ico, f);
	}else if(f->type == net_frame_kill && ico->control){
		recv_kill(ico);
	}else{
		ok = false;
	}
	release_lock(&system.p_lock);
	return ok;
}

cap_id net_connect(void){
	cap_id cap = { 0 };
	while(grab_lock(&system.p_lock)) ;
	if(system.net == NULL){
		ipc_cap_object_t *ico = ipc_object_create((cap_id[2]){ { 0 }, { 0 } }, (process_t *[2]){ NULL, NULL });
		if(ico != NULL){
			ico->link[1].machine = NET_KERNEL;
			cap = cap_give_end(ico, 0, running_proc(), ipc_cap_t);
			system.net = (cap.id != 0) ? ico : NULL;
			running_proc()->tied |= (cap.id != 0) ? tied_net : 0;
		}
	}
	release_lock(&system.p_lock);
	return cap;
}

static u32 our_name; // what every machine calls this one (0: we haven't been told yet)

cap_id net_machine_up(net_id machine, u32 name, u32 our){
	const cap_id first = { FIRST_LINK };
	cap_id cap = { 0 };
	int side;
	if(!from_net_program() || machine == BADHOST || machine == ALLHOST || machine == NET_KERNEL){
		return cap;
	}
	while(grab_lock(&system.p_lock)) ;
	our_name = our;
	if(find_link(machine, (cap_id){ 0 }, first, &side) == NULL){
		ipc_cap_object_t *ico = net_new_link(machine, first);
		if(ico != NULL){
			ico->name = name;
			cap = cap_give_end(ico, 0, running_proc(), ipc_cap_t);
		}
	}
	release_lock(&system.p_lock);
	return cap;
}

net_id net_find_machine(u32 name){
	net_id found = BADHOST;
	for(u32 i = 0; i < system.rcaps->size && name != 0; i++){
		const cap_t *c = &system.rcaps->table[i];
		if(c->kernel.type == remote_cap_t && c->info.ico->link[1].cid.id == FIRST_LINK && c->info.ico->name == name){
			found = c->info.ico->link[1].machine;
		}
	}
	return found;
}

bool net_is_us(u32 name){
	return name != 0 && name == our_name;
}

u32 net_name_of(net_id machine){
	int side;
	if(machine == BADHOST){
		return our_name;
	}
	const ipc_cap_object_t *ico = find_link(machine, (cap_id){ 0 }, (cap_id){ FIRST_LINK }, &side);
	return (ico != NULL) ? ico->name : 0;
}

// Close every end that's on a machine, or on any
static void close_links(net_id machine){
	for(u32 i = 0; i < system.rcaps->size; i++){
		cap_t *c = &system.rcaps->table[i];
		if(c->kernel.type != remote_cap_t){
			continue;
		}
		ipc_cap_object_t *ico = c->info.ico;
		const int side = (ico->link[0].machine != BADHOST && ico->cap[0].id == c->id.id) ? 0 : 1;
		if(machine == ALLHOST || ico->link[side].machine == machine){
			close_link(ico, side);
		}
	}
}

bool net_machine_gone(net_id machine){
	if(!from_net_program() || machine == BADHOST || machine == ALLHOST){
		return false;
	}
	while(grab_lock(&system.p_lock)) ;
	net_move_lost(machine);
	close_links(machine);
	process_end_all(machine);
	release_lock(&system.p_lock);
	return true;
}

void net_lost(void){
	system.net = NULL;
	net_move_lost(ALLHOST);
	close_links(ALLHOST);
	process_end_all(ALLHOST);
}
