//              ---- bfos-net.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// What we call another machine, for as long as we can talk to it. (It's a new one if it's
// lost, and then comes back. The program that connects us chooses them: see net_connect)
typedef u32 net_id;

#define BADHOST 0x0
#define ALLHOST 0xFFFFFFFF
#define NET_KERNEL 0xFFFFFFFE // (the end of system.net that's the kernel's)

net_id better_host(void);

struct ipc_cap_object_s;
struct ipc_mesg_s;

// An end of an IPC connection that's on another machine. (machine is BADHOST if it isn't)
typedef struct net_link_s {
	net_id machine;
	cap_id cid; // the cap_id that the remote kernel has in its rcaps table (0: it hasn't said yet)
} net_link_t;

// An end that's going to another machine in a message
typedef struct net_end_s {
	cap_id from; // what the sender's kernel calls it (0: it couldn't be sent)
	cap_id other; // and the other end, if that's on the machine that this is going to
	u32 waiting; // are there messages for it, which come next ?
	u32 done; // how much of the first of them has been received
	u32 process; // it's a cap for a process
} net_end_t;

// stuff used by syscalls.c
// These are for the program that connects us to the other machines ("cluster"). It gets a cap,
// and what it receives from that is a net_id, and then what to send to that machine: all of it
// has to get there, in order and only once, or that machine has to be given up on. What's
// in it is the kernels' business
cap_id net_connect(void); // (0: there is one already)
// We can talk to this machine. Returns a cap to whatever program connects it (0: we can't)
cap_id net_machine_up( net_id machine );
// Or we can't any more: everything there is gone, as far as we're concerned
bool net_machine_gone( net_id machine );
// Is there one with this number ?
bool net_has_machine( net_id machine );
// Something has come from a machine. false: it makes no sense (or there's no memory), so it should
// be given up on
bool net_recv( net_id machine , pointer data , size_t size );

// Send a message to an end that's on another machine, with these caps in it
void net_send_mesg(struct ipc_cap_object_s *ico, int side, struct ipc_mesg_s *im, const net_end_t *ends);
// Tell it that we've received the first message that we hadn't
void net_send_received(struct ipc_cap_object_s *ico, int side);
void net_send_close(struct ipc_cap_object_s *ico, int side); // that the other end's gone
// Ask for a new connection to whoever has this end. ico is the new one, and its link is to the
// same machine
void net_send_create(struct ipc_cap_object_s *to, int side, struct ipc_cap_object_s *ico, int new_side);
// A connection that has one end on another machine, and nothing at the other one yet: that's
// end 0. (NULL: there's no memory)
struct ipc_cap_object_s *net_new_link(net_id machine, cap_id cid);
// This end is going to another machine. Send what this fills in, and then the messages that are
// waiting for it. (false: there's no memory, and it's still here)
bool net_send_end(struct ipc_cap_object_s *ico, int side, net_id machine, net_end_t *moved);
void net_send_waiting(const net_end_t *ends, size_t count);
// Hold a connection, as the process that has this end is being moved (hold.c). Whatever is sent to it waits, wherever that's
// from, and what's been sent has got here once net_hold_state says so
enum hold_state { hold_none, hold_asked, hold_done, hold_refused };
void net_hold(struct ipc_cap_object_s *ico, int side);
// Has our end asked, and hasn't had the answer yet ? (Even if it doesn't want to know now)
bool net_hold_unanswered(const struct ipc_cap_object_s *ico);
enum hold_state net_hold_state(const struct ipc_cap_object_s *ico, int side);
void net_release(struct ipc_cap_object_s *ico, int side);
// Processes on other machines (process.c). What's here is the same as for one that's on this one,
// other than that the thread waits. again: it has been, and this is the same system call
cap_id net_process_create(net_id machine, bool again); // (0: it can't be done)
bool net_process_map(cap_id cap, pointer start, pointer lstart, size_t size, bool read_only, bool again);
bool net_process_start(cap_id cap, pointer start, pointer stack, bool again);
void net_process_kill(cap_id cap); // (it doesn't wait)
struct process_s;
struct thread_s;
void net_forget_thread(struct process_s *p, struct thread_s *t); // it's gone, so it won't get its answer
// Wait for another machine: this thread does the same system call again when there's news.
// (Returns false)
bool net_wait(void);
// The program that connects us has gone, so everything on other machines is
void net_lost(void);
