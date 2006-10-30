//              ---- int_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) int_init(void){
	if(!syscalls_init()){
		return false;
	}
	return init_int();
}

bool __attribute__((section("init"))) int_init_mm(void){
	return init_int_mm();
}

bool wait_irq( pointer irq ){
	debug_printf("wait_irq: NOT IMPLEMENTED (%i)\n", irq);
	return false;
}
