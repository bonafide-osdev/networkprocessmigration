//              ---- multiboot.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"

multiboot_t *mb_info;

#define MAX_MODULES 128

void __attribute__((section("init"))) multiboot_add_screen(void){
	const multiboot_t *mb = mb_info;
	if(!(mb->flags & MB_SCREEN) || mb->screen_type != MB_SCREEN_RGB || !(mb->flags & MB_MODULES)){
		return;
	}
	// (GRUB's list has no room for another)
	static module_t modules[MAX_MODULES + 1];
	static char name[] = "screen x"; // (the x is for loader: it isn't a program)
	static union {
		struct screen_info info;
		u8 page[PAGE_SIZE]; // (programs get all of it)
	} screen __attribute__((aligned(PAGE_SIZE)));
	if(mb->module_count > MAX_MODULES){
		debug_printf("there are too many modules to say what the screen is\n");
		return;
	}
	screen.info = (struct screen_info){
		.size = sizeof(screen.info),
		.address_low = mb->screen_low,
		.address_high = mb->screen_high,
		.pitch = mb->screen_pitch,
		.width = mb->screen_width,
		.height = mb->screen_height,
		.bits = mb->screen_bits,
		.red_at = mb->screen_colours[0], .red_bits = mb->screen_colours[1],
		.green_at = mb->screen_colours[2], .green_bits = mb->screen_colours[3],
		.blue_at = mb->screen_colours[4], .blue_bits = mb->screen_colours[5],
	};
	for(u32 i = 0; i < mb->module_count; i++){
		modules[i] = mb->modules[i];
	}
	modules[mb->module_count] = (module_t){
		.module_start = (pointer)&screen,
		.module_end = (pointer)&screen + sizeof(screen.info),
		.name = name,
	};
	mb_info->modules = modules;
	mb_info->module_count++;
	debug_printf("The screen is %i by %i, with %i bits a pixel\n", (int)screen.info.width, (int)screen.info.height, (int)screen.info.bits);
}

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
