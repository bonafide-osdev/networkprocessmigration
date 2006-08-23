//              ---- mm_main.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) mm_init(void){
	phys_init_first();
	init_paging();
	phys_init();
	virt_init();
	init_paging_mm();
	return true;
}
