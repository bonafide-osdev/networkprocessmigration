//              ---- local.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// What the kernels say to each other (see link.c)
enum net_frame_type {
	net_frame_mesg = 1, // a message (info: how much of it was received already, somewhere else)
	net_frame_received, // the first of your messages has been
	net_frame_close, // the other end's gone
	net_frame_link, // from is what to call this connection
	net_frame_create, // make a new connection to whoever this is for (info: what we call it)
	net_frame_made, // that's done (info: which cap they have for it)
	// These are about processes: see process.c
	net_frame_process, // make a process (info: NET_ARCH). from is a connection for what's done to it
	net_frame_map, // give it some memory (a net_map_t, and what's in it)
	net_frame_start, // start a thread in it (a net_start_t)
	net_frame_kill, // end it. (There's no answer to this one)
	// And these are for moving one: see hold.c
	net_frame_hold, // don't say anything more about this connection (info: which time)
	net_frame_held, // we won't, after this (info: the same, and HOLD_REFUSED)
	net_frame_release, // you can again
	net_frame_claim, // it's come here from another machine (its name): from is what to call it now
	net_frame_please, // move the process to the machine with this name (a net_please_t. info: a number for the answer)
	net_frame_result, // that's done (info: that number, and a u32: a move_result)
	// move.c, which says when. (info: which move this is, as the machine that has the process numbers them)
	net_frame_move_ask, // can you take a process ? (a net_ask_t)
	net_frame_move_pages, // here's some of its memory (a net_pages_t, and the pages)
	net_frame_move_state, // and part of the rest (from: how much there is of that, to: where this part goes)
	net_frame_move_go, // it's yours
	net_frame_move_cancel, // it isn't coming
	net_frame_move_answer // to each of those but the last one (from: a move_result)
};

typedef struct net_frame_s {
	u32 type;
	cap_id to; // which connection it's about: what the one that gets it calls it (0: we don't know)
	cap_id from; // and what we do
	u32 info;
	u32 count; // how many caps are in the message (a net_end_t for each is next)
	u32 size; // and how much data (which is after those)
} net_frame_t;

// What the connection between the programs that connect each machine is called, on both of
// them. (No cap's id is ever this)
#define FIRST_LINK 1

// link.c (all with system.p_lock)
// Send something to another machine's kernel
void send_frame(net_id machine, const net_frame_t *f, const net_end_t *ends, const void *data);
// Send something about a connection, to where this end is
void send_about(ipc_cap_object_t *ico, int side, net_frame_t f, const net_end_t *ends, const void *data);
// Which connection is this, that another machine told us about ? And which end is there
ipc_cap_object_t *find_link(net_id machine, cap_id to, cap_id from, int *side);
// We don't want an end that another machine has sent us
void refuse_end(net_id machine, cap_id from);

// process.c: what another machine wants done with a process here. (ico is its connection to it)
#define NET_MAP_PAGES 16 // the most in one net_frame_map
#define NET_MAP_MAX (sizeof(net_map_t) + NET_MAP_PAGES * PAGE_SIZE)

typedef struct net_map_s {
	pointer start;
	u32 pages;
	u32 empty; // a bit for each that has only 0s in it. (The others come after this)
	u32 read_only;
} net_map_t;

typedef struct net_start_s {
	pointer start;
	pointer stack;
} net_start_t;

// hold.c: one of those three has come
#define HOLD_REFUSED 0x80000000
// This end, which was on another machine, is here now
void net_hold_home(ipc_cap_object_t *ico, int side);
void recv_hold(ipc_cap_object_t *ico, int side, const net_frame_t *f);

// This end's process has gone to another machine, which link says, so say what's been held to that one
void net_hold_moved(ipc_cap_object_t *ico, int side);
// That's what it's said
void recv_claim(net_id machine, const net_frame_t *f);
// It's come here, and the other end is on a machine that we passed things on to
void net_hold_joined(ipc_cap_object_t *ico, int side);

// move.c: moving a process
#define NET_FEATURES 3

typedef struct net_ask_s {
	u32 arch;
	u32 size; // of what a process is sent as, so that a different kernel says no
	u32 features[NET_FEATURES]; // what our processor can do
	u32 home; // the name of the machine that it belongs to
	u32 pages; // how much memory it has
} net_ask_t;

typedef struct net_please_s {
	u32 to;
	u32 asker; // the name of the machine to tell
} net_please_t;

void recv_please(ipc_cap_object_t *ico, const net_frame_t *f); // (ico is its connection to the process)
void recv_result(const net_frame_t *f);

#define NET_PAGE_READ_ONLY 1
#define NET_PAGE_GONE 2 // it's been sent before, but it's all 0 now, or isn't there

typedef struct net_pages_s {
	u32 count;
	pointer pages[NET_MAP_PAGES]; // where they are, and those. (The pages that aren't gone come after this)
} net_pages_t;

#define NET_PAGES_MAX (sizeof(net_pages_t) + NET_MAP_PAGES * PAGE_SIZE)
#define NET_STATE_PART 0x8000

bool net_move_recv(net_id machine, const net_frame_t *f); // (without system.p_lock)
void net_move_lost(net_id machine); // (or ALLHOST)

void recv_process(net_id machine, const net_frame_t *f);
void recv_map(ipc_cap_object_t *ico, const net_frame_t *f);
void recv_start(ipc_cap_object_t *ico, const net_frame_t *f);
void recv_kill(ipc_cap_object_t *ico);
