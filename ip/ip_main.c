//              ---- ip_main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool __attribute__((section("init"))) ip_init(void){
	return true;
}
