//              ---- fpu.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "../local.h"
#include "local.h"

// A thread doesn't have any FPU (or SSE) state until it first uses it: the
// processor's told to cause an interrupt then (fpu_use). So it's only saved
// and restored for the threads that do. The kernel doesn't use it at all.

#define CR0_MP 0x02 // fwait causes the interrupt too
#define CR0_EM 0x04 // there's no FPU
#define CR0_TS 0x08 // cause the interrupt
#define CR0_ET 0x10 // there's an FPU
#define CR0_NE 0x20 // errors cause interrupt 0x10, not an IRQ
#define CR4_OSFXSR 0x200 // SSE can be used, as we save it
#define CR4_OSXMMEXCPT 0x400 // and we know about its errors (interrupt 0x13)

static bool has_fxfpu; // the fxsave instruction, which saves SSE's registers too
static task_fpu_t fpu_clean; // what a thread starts with

static bool has_fpu_state(void){
	return running_thread() != NULL && running_thread()->fpu_data != NULL;
}

// fxsave needs it to be 16-byte aligned, which virt_malloc's memory might not be
static task_fpu_t *fpu_state(thread_t *t){
	return (task_fpu_t *)(((pointer)t->fpu_data + 15) & ~15);
}

static void fpu_load(const task_fpu_t *state){
	if(has_fxfpu){
		__asm__ volatile("fxrstor %0" : : "m"(*state));
	}else{
		__asm__ volatile("fnclex; frstor %0" : : "m"(*state));
	}
}

bool __attribute__((section("init"))) fpu_init(void){
	if(!(read_cr0() & CR0_ET)){
		debug_printf("Get a processor with a floating point unit !!!!\n");
		return false;
	}
	has_fxfpu = cpuid_check_flag(24);
	if(has_fxfpu){
		write_cr4(read_cr4() | CR4_OSFXSR | (cpuid_check_flag(25) ? CR4_OSXMMEXCPT : 0));
	}
	write_cr0((read_cr0() & ~(CR0_EM | CR0_TS)) | CR0_MP | CR0_NE);
	__asm__ volatile("fninit");
	if(has_fxfpu){ // (all 0 other than these, so nothing's left from boot)
		fpu_clean.data[0] = 0x37F; // the FPU's control word, as fninit leaves it
		fpu_clean.data[6] = 0x1F80; // and SSE's
	}else{
		__asm__ volatile("fnsave %0" : "=m"(fpu_clean));
	}
	write_cr0(read_cr0() | CR0_TS);
	return true;
}

// The running thread is going to use it for the first time
void fpu_use(void){
	thread_t *t = running_thread();
	t->fpu_data = virt_malloc(sizeof(task_fpu_t) + 8); // (room to align it)
	if(t->fpu_data == NULL){
		debug_printf("No memory for a thread's FPU state\n");
		thread_delete_self();
		return;
	}
	clear_ts();
	fpu_load(&fpu_clean);
}

// For a thread that isn't running (see task/move.c)
void fpu_copy(const thread_t *t, task_fpu_t *to){
	memcpy(to, fpu_state((thread_t *)t), sizeof(task_fpu_t));
}

bool fpu_give(thread_t *t, const task_fpu_t *from){
	t->fpu_data = virt_malloc(sizeof(task_fpu_t) + 8);
	if(t->fpu_data != NULL){
		memcpy(fpu_state(t), from, sizeof(task_fpu_t));
	}
	return t->fpu_data != NULL;
}

// Call these before and after switching threads
void fpu_save(void){
	if(!has_fpu_state()){
		return;
	}
	task_fpu_t *state = fpu_state(running_thread());
	if(has_fxfpu){
		__asm__ volatile("fxsave %0" : "=m"(*state));
	}else{
		__asm__ volatile("fnsave %0" : "=m"(*state));
	}
}

void fpu_restore(void){
	if(has_fpu_state()){
		clear_ts();
		fpu_load(fpu_state(running_thread()));
	}else{
		write_cr0(read_cr0() | CR0_TS);
	}
}

// The running thread wanted to know about errors, but there's no way to tell
// it yet: it carries on without
void fpu_fault(void){
	fpu_load(&fpu_clean);
}
