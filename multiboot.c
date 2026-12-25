//              ---- multiboot.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"

multiboot_t *mb_info;

// 'name' is always ended by a NUL, 'module_size' is where to put the size
bool module_details(pointer index, pointer name, size_t name_length, pointer module_size){
	if(mb_info->module_count <= index || name_length == 0){
		return false;
	}
	module_t *mb_module = mb_info->modules;
	size_t i;
	for(i = 0; i < name_length - 1 && mb_module[index].name[i] != '\0'; i++){
		((char *)name)[i] = mb_module[index].name[i];
	}
	((char *)name)[i] = '\0';
	*((size_t *)module_size) = mb_module[index].module_end - mb_module[index].module_start;
	return true;
}

// The pages aren't writable: a process that writes to one gets a copy of it
bool module_map(pointer index, pointer vaddr, size_t size){
	if(mb_info->module_count <= index || vaddr % PAGE_SIZE){
		return false;
	}
	const module_t *mod = &mb_info->modules[index];
	if(size > mod->module_end - mod->module_start){
		size = mod->module_end - mod->module_start;
	}
	running_proc()->tied |= tied_module;
	for(pointer i = 0; i < size; i += PAGE_SIZE){
		if(!paging_map(vaddr + i , mod->module_start + i , USER_MODE | PRESENT)){
			return false;
		}
	}
	return true;
}
