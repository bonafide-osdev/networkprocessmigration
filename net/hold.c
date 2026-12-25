//              ---- hold.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Holding a connection, while the process that has one end of it is moved (see task/move.c).
//
// The machine that has the process asks the one that has the other end to hold it. That one says "held", and after that it
// says nothing at all about this connection until it's released. As what the kernels say gets there in order, everything
// that was on its way has got here before "held" does. So nothing's in the middle of anything then.
//
// Programs hardly notice. What they send is kept here, as it is when it's waiting to be received. But caps
// can't be sent until it's known where to, so whoever sends some waits (see ipc_is_held).
//
// If the other end isn't there, but that machine passes things on to it, then it passes these on too. And if the process
// that has the other end is being moved as well, the answer's no.
//
// An end isn't sent anywhere until everything that it's asked has been answered. We'd pass the answers on to where it is then,
// which could have asked something itself.
//
// Once the process has gone, the machine that has it now claims them: then all of that's sent there instead.

// Is this ours, so that nobody else has to be asked ?
static bool is_here(const ipc_cap_object_t *ico, int side){
	return ico->link[side].machine == BADHOST;
}

void net_hold(ipc_cap_object_t *ico, int side, u32 to){
	if(ico->held[side]){
		return;
	}
	ico->refused = ico->held[!side] && ico->proc[!side] != ico->proc[side]; // (or they're both ours)
	ico->unreachable = false;
	ico->held[side] = true;
	if(!ico->refused && !is_here(ico, !side)){
		ico->hold = (ico->hold + 1) & ~HOLD_REFUSED;
		ico->asked = true;
		send_about(ico, !side, (net_frame_t){ .type = net_frame_hold, .info = ico->hold, .size = sizeof(to) }, NULL, &to);
	}
}

bool net_hold_unanswered(const ipc_cap_object_t *ico){
	return ico->hold != ico->answered && (!is_here(ico, 0) || !is_here(ico, 1));
}

void net_hold_home(ipc_cap_object_t *ico, int side){
	// (what's been asked there gets no answer now)
	ico->answered = ico->hold;
	if(!is_here(ico, !side) && ico->passed[!side] != 0){
		ico->passing[!side] = false;
		send_about(ico, !side, (net_frame_t){ .type = net_frame_held, .info = ico->passed[!side] | HOLD_REFUSED }, NULL, NULL);
		ico->passed[!side] = 0;
	}
}

enum hold_state net_hold_state(const ipc_cap_object_t *ico, int side){
	if(!ico->held[side]){
		return hold_none;
	}
	if(ico->refused){
		return ico->unreachable ? hold_unreachable : hold_refused;
	}
	return (ico->asked && !is_here(ico, !side)) ? hold_asked : hold_done; // (it can have come here, or gone)
}

// Say all that's been kept
static void release(ipc_cap_object_t *ico, int side){
	ico->held[side] = false;
	if(is_here(ico, side)){
		ico->late_received[side] = 0; // (nobody else has to know)
	}else{
		for(; ico->late_received[side] > 0; ico->late_received[side]--){
			net_send_received(ico, side);
		}
		for(ipc_mesg_t *im = ico->mesgs[side]; im != NULL; im = im->next){
			if(!im->sent){
				net_send_mesg(ico, side, im, NULL);
			}
		}
		if(ico->late_kill){
			send_about(ico, side, (net_frame_t){ .type = net_frame_kill }, NULL, NULL);
			ico->late_kill = false;
		}
	}
	if(ico->proc[!side] != NULL){
		ipc_wake(ico->proc[!side]); // (something could be waiting for this)
	}else if(ico->late_close){
		ico->late_close = false;
		ipc_mesgs_free(ipc_object_close(ico, !side));
	}
}

void net_release(ipc_cap_object_t *ico, int side){
	if(!ico->held[side]){
		return;
	}
	if(!ico->refused && !is_here(ico, !side)){
		send_about(ico, !side, (net_frame_t){ .type = net_frame_release }, NULL, NULL);
	}
	ico->asked = ico->refused = false;
	release(ico, side);
}

void net_hold_moved(ipc_cap_object_t *ico, int side){
	ico->answered = ico->hold;
	ico->asked = ico->refused = false;
	ico->late_close = ipc_object_gone(ico, !side);
	release(ico, side);
}

void net_hold_joined(ipc_cap_object_t *ico, int side){
	send_about(ico, !side, (net_frame_t){ .type = net_frame_release }, NULL, NULL);
}

void recv_claim(net_id machine, const net_frame_t *f){
	ipc_cap_object_t *ico = cap_find_r(f->to);
	const net_id from = (f->size == sizeof(u32)) ? net_find_machine(*(const u32 *)(f + 1)) : BADHOST;
	const int side = (ico != NULL && ico->cap[0].id == f->to.id && ico->link[0].machine != BADHOST) ? 0 : 1;
	if(ico == NULL || from == BADHOST || ico->link[side].machine != from || !ico->held[side]){
		refuse_end(machine, f->from); // (we'd given up on where it was)
		return;
	}
	ico->link[side] = (net_link_t){ .machine = machine, .cid = f->from };
	if(!is_here(ico, !side)){
		net_hold_joined(ico, side);
	}
	net_hold_moved(ico, side);
}

// side is the end that said it
void recv_hold(ipc_cap_object_t *ico, int side, const net_frame_t *f){
	const bool passed_on = !is_here(ico, !side);
	const u32 which = f->info & ~HOLD_REFUSED;
	if(f->type == net_frame_hold){
		const u32 to = (f->size == sizeof(u32)) ? *(const u32 *)(f + 1) : 0;
		if(to != 0 && !net_is_us(to) && net_find_machine(to) == BADHOST){
			send_about(ico, side, (net_frame_t){ .type = net_frame_held, .info = which | HOLD_REFUSED, .size = sizeof(to) }, NULL, &to);
		}else if(ico->held[!side] || ico->held[side]){
			send_about(ico, side, (net_frame_t){ .type = net_frame_held, .info = which | HOLD_REFUSED }, NULL, NULL);
		}else if(passed_on){
			ico->passed[side] = which;
			ico->passing[side] = true;
			// (we're who has to talk to the new one, not whoever we pass it on to)
			send_about(ico, !side, (net_frame_t){ .type = net_frame_hold, .info = which }, NULL, NULL);
		}else{
			ico->held[side] = true;
			send_about(ico, side, (net_frame_t){ .type = net_frame_held, .info = which }, NULL, NULL);
		}
	}else if(f->type == net_frame_held){
		if(passed_on){
			if(ico->passed[!side] == which){
				ico->held[!side] = ico->passing[!side] && !(f->info & HOLD_REFUSED);
				ico->passed[!side] = 0;
				ico->passing[!side] = false;
			}
			send_about(ico, !side, *f, NULL, f + 1);
		}else if(ico->hold == which){ // (or it's the answer to one that we gave up on)
			ico->answered = which;
			if(ico->proc[!side] != NULL){
				ipc_wake(ico->proc[!side]); // (it could be waiting to send this end)
			}
			if(!ico->asked){
				return;
			}
			ico->asked = false;
			ico->refused = (f->info & HOLD_REFUSED) != 0;
			ico->unreachable = ico->refused && f->size > 0;
		}
	}else if(passed_on){
		ico->passing[side] = ico->held[side] = false;
		send_about(ico, !side, *f, NULL, NULL);
	}else if(ico->held[side]){
		ico->answered = ico->hold; // (as all of ours came before what we said to this one)
		release(ico, side);
	}
}
