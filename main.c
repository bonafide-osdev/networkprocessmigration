//              ---- main.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"

pointer __attribute__((section("initdata"))) initial_stack[1024];
pointer initial_stack2[1024];
pointer * next_kstack = &initial_stack[1023];


static void halt(void){
	__asm__ volatile("cli ; hlt");
}

// (called by start.s)
void entry(void);
void smp_entry(void);

void entry(void){
	next_kstack = &initial_stack2[1023];
	init_debug(); // setup the arch-dependant debug
	debug_printf("NPM (network process migration), a kernel for BFOS\nStarting up\n");
	debug_printf("system: ");
	if(!system_init()){
		debug_printf("FAILED\n");
		goto hlt;
	}
	debug_printf("OK\nTime: ");
	if(!time_init()){
		debug_printf("FAILED\n");
		goto hlt;
	}
	debug_printf("OK\nInterrupts: ");
	if(!int_init()){
		debug_printf("FAILED\n");
		goto hlt;
	}
	debug_printf("success\nMM: ");
	if(!mm_init()){
		debug_printf("FAILED");
		goto hlt;
	}
	debug_printf("success\nINT: (post MM)");
	if(!int_init_mm()){
		debug_printf("FAILED");
		goto hlt;
	}
	debug_printf("OK\nTasking: \n");
	if(!task_init()){
		debug_printf("FAILED");
		goto hlt;
	}
	debug_printf("success\nCAP: ");
	if(!cap_init()){
		debug_printf("FAILED");
		goto hlt;
	}
	debug_printf("success\nIPC: ");
	if(!ip_init()){
		debug_printf("FAILED");
		goto hlt;
	}
	debug_printf("sucess\n");
	/* Create a task using the loader, a multiboot module */
	module_t *mb_module = NULL;
	for(u32 i = 0; i < mb_info->module_count && mb_module == NULL; i++) {
		if(strcmp(mb_info->modules[i].name, "loader.bin") == 0) {
			mb_module = &mb_info->modules[i];
		}
	}
	if(mb_module != NULL) {
		debug_printf("Loading module %s\n", mb_module->name);
		/* ### - it stops running somewhere between here */
		process_t *p = arch_process_create(false);
		if(p != NULL){
			p->rights = right_all;
		}
		unsigned int *image = (unsigned int *)mb_module->module_start;
		cap_t *c = arch_thread_create(p, image[5], 0);
		if(c == NULL){
			debug_printf("FAILED\n");
			goto hlt;
		}
		set_description(p, "loader");
		running_thread() = c->info.thread; // (so that this is its memory)
		u32 cr3 = read_cr3();
		debug_printf("cr3 = 0x%x (0x%x)\n",cr3,p->page_directory);
		write_cr3(p->page_directory);
		/* and here */
		/* Should do address sanity checks, but blah.. */
		debug_printf("image\n");
		if(image[0] == 0x12345678) {
			/* We can load this */
			debug_printf("\tMagic ok\n");
			debug_printf("\tLoad address = %x\n", image[1]);
			debug_printf("\tText/data end = %x\n", image[2]);
			debug_printf("\tBSS start = %x\n", image[3]);
			debug_printf("\tBSS end = %x\n", image[4]);
			debug_printf("\tEntry point = %x\n", image[5]);
			/* Allocate t/d */
			if(vus_falloc(p, image[1], image[2]-image[1]) == false) {
				debug_printf("Failed to vus_falloc mem for td\n");
				goto hlt;
			}
			/* Copy over */
			memcpy((void *)image[1], image, image[2]-image[1]);
			/* Allocate the BSS (new pages are always clear) */
			if(vus_falloc(p, image[3], image[4]-image[3]) == false) {
				debug_printf("Failed to vus_falloc mem for BSS\n");
				goto hlt;
			}
			running_thread() = NULL; // (it starts once there are interrupts)
		} else {
			debug_printf("\tBad voodoo\n");
			goto hlt;
		}
		write_cr3(cr3);
	} else {
		debug_printf("Couldn't find the loader\n");
	}
	while(1){
		__asm__ volatile("sti; hlt");
	}
hlt:
	halt();
}

void smp_entry(void){
	debug_printf("NPM started on another CPU");
}
