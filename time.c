//              ---- time.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"

bool __attribute__((section("init"))) time_init(void){
	return init_time(); // call the arch-depend version and return (we do nothing)
}

void next_split_second(void){ // call me every 1/100th of a second
	static int ss = 0;
	system.time++;
	ss++;
	
	if(ss == 100){
		// do stuff we do every 1sec (load time etc)
		ss = 0;
	}
}
