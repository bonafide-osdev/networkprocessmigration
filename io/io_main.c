//              ---- io_main.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool io_grab_ports( pointer start , size_t size ){
	debug_printf("io_grab_ports: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", start, size);
	return false;
}

bool io_release_ports( pointer start , size_t size ){
	debug_printf("io_release_ports: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", start, size);
	return false;
}
