//              ---- bfos-all.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

u8 cmos_read(u16 id){
	outportb(0x70,id);
	return inportb(0x71);
}

u8 date_read(u8 num){
	u8 temp;
	temp = cmos_read(num);
	return (((temp / 16)*10)+(temp%16));
}
