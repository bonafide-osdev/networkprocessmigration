//              ---- system.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"

system_t system;

arch_cpu_t default_cpu;

bool __attribute__((section("init"))) system_init(void){
	system.process = NULL; // no processes
	system.p_lock = initial_lock; // setup the process list lock
	system.process_count = 0x0; // no processes
	system.finished = NULL;
	system.orphans = false;
	system.ipc_order = 0; // no messages
	system.rcaps = NULL; // no captable
	system.net = NULL; // no network
	system.cpu_count = 0x1; // just the BP
	system.cpu = &default_cpu; // install a temp cpu
	system.cpu[0].current_t = NULL; // no thread is running
	return init_system();
};
