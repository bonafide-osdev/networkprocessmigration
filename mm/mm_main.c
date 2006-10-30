//              ---- mm_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) mm_init(void){
	system.k_virt_start = 0x400000;
	system.k_virt_stop = PHYS_MEM_INFO;
	system.u_virt_start = KERNEL_END + 1;
	system.u_virt_stop = 0xFFC00000; // (the page tables are after it)
	phys_init_first();
	paging_init();
	phys_init();
	virt_init();
	paging_init_mm();
	return true;
}
