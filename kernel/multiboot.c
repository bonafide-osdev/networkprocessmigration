//              ---- multiboot.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"

struct multiboot *mb_info;

bool module_details(pointer index, pointer name, size_t name_length, pointer module_size){
	print("module_details: NOT IMPLEMENTED\n");
	return false;
}

bool module_map(pointer index, pointer vaddr, size_t size){
	print("module_map: NOT IMPLEMENTED\n");
	return false;
}
