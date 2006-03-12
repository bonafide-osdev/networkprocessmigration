//              ---- main.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// is copyright 2006 Henry Harrington, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"

pointer __attribute__((section("initdata"))) initial_stack[1024];
pointer initial_stack2[1024];
pointer * next_kstack = &initial_stack[1023];


static void halt(void){
	__asm__ volatile("cli ; hlt");
}

// Create a process from a multiboot module
static bool load_module(unsigned int module_num){
	if(module_num >= mb_info->module_count) {
		print("load_module: module %u out of range\n", module_num);
		return false;
	}
	struct module *mb_module = &mb_info->modules[module_num];
	unsigned int *image = (unsigned int *)mb_module->module_start;
	print("Loading module %s\n", mb_module->name);
	/* Should do address sanity checks, but blah.. */
	if(image[0] != 0x12345678) {
		print("\tBad magic\n");
		return false;
	}
	/* We can load this */
	print("\tMagic ok\n");
	print("\tLoad address = %x\n", image[1]);
	print("\tText/data end = %x\n", image[2]);
	print("\tBSS start = %x\n", image[3]);
	print("\tBSS end = %x\n", image[4]);
	print("\tEntry point = %x\n", image[5]);

	struct process *p = arch_process_create(false);
	if(p == NULL){
		print("ERROR\n");
		return false;
	}
	// (the process's memory is allocated by this thread, which never runs)
	running_thread() = arch_thread_create(p, 0, 0, false)->info.thread;
	if(running_thread() == NULL){
		print("ERROR\n");
		return false;
	}
	u32 cr3 = (pointer)read_cr3();
	print("cr3 = 0x%lx (0x%lx)\n",cr3,p->page_directory);
	write_cr3((u32 *)p->page_directory);
	bool ok = false;
	/* Allocate t/d */
	if(vus_falloc(image[1], image[2]-image[1]) == false) {
		print("Failed to vus_falloc mem for td\n");
	/* Allocate the BSS */
	} else if(vus_falloc(image[3], image[4]-image[3]) == false) {
		print("Failed to vus_falloc mem for BSS\n");
	} else {
		/* Copy over, and clear the BSS */
		memcpy((void *)image[1], image, image[2]-image[1]);
		memset((u32 *)image[3], 0, image[4]-image[3]);
		arch_thread_create(p, image[5], 0, true);
		ok = true;
	}
	/* FIXME: if that failed, should kill the unfinished process, not sure how to */
	running_thread() = NULL;
	write_cr3((u32 *)cr3);
	return ok;
}

// (called by start.s)
void entry(void);
void smp_entry(void);

void entry(void){
	next_kstack = &initial_stack2[1023];
	init_debug(); // setup the arch-dependant debug
	print("NPM (network process migration), a kernel for BFOS\nStarting up\n");
	print("system: ");
	if(!system_init()){
		print("FAILED\n");
		goto hlt;
	}
	print("OK\nTime: ");
	if(!time_init()){
		print("FAILED\n");
		goto hlt;
	}
	print("OK\nInterrupts: ");
	if(!int_init()){
		print("FAILED\n");
		goto hlt;
	}
	print("success\nMM: ");
	if(!mm_init()){
		print("FAILED");
		goto hlt;
	}
	print("success\nINT: (post MM)");
	if(!int_init_mm()){
		print("FAILED");
		goto hlt;
	}
	print("OK\nTasking: \n");
	if(!task_init()){
		print("FAILED");
		goto hlt;
	}
	print("success\nCAP: ");
	if(!cap_init()){
		print("FAILED");
		goto hlt;
	}
	print("success\nIPC: ");
	if(!ip_init()){
		print("FAILED");
		goto hlt;
	}
	print("sucess\n");
	if(mb_info->module_count == 0) {
		print("Not loading anything\n");
	}
	for(unsigned int i = 0; i < mb_info->module_count; i++) {
		load_module(i);
	}
	while(1){
		__asm__ volatile("sti; hlt");
	}
hlt:
	halt();
}

void smp_entry(void){
	print("NPM started on another CPU");
}
