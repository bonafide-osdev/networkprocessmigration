//              ---- mm_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) mm_init(void){
	system.k_virt_stop = PHYS_MEM_INFO;
	system.u_virt_start = KERNEL_END + 1;
	system.u_virt_stop = 0xFFC00000; // (the page tables are after it)
	// (what's mapped where it is, up to there, isn't the kernel's to give out)
	if(!phys_init_first(&system.k_virt_start)){
		return false;
	}
	paging_init();
	phys_init();
	virt_init();
	paging_init_mm();
	return true;
}
