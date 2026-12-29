//              ---- bfos-io.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)


#define IO_PORTS 0x10000

// Some of the ports that a process has asked for
typedef struct io_range_s {
	pointer start;
	size_t size;
	struct io_range_s *next;
} io_range_t;

struct process_s;
void io_release_all(struct process_s *p); // it has ended

// stuff used by syscalls.c
// (any process can use any port. This is so that two of them don't use the same ones,
// if they both ask first)
bool io_grab_ports( pointer start , size_t size );
bool io_release_ports( pointer start , size_t size );
