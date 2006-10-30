//              ---- queue.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// The threads that can run
static thread_t *thread_s; // start (next to run)
static thread_t *thread_e; // end (add onto here)
static thread_t *sleep_q;
static thread_t *wait_ipc;

bool __attribute__((section("init"))) queues_init(void){
	thread_s = thread_e = NULL;
	debug_printf("thread_q: is ready!\n");
	sleep_q = NULL;
	wait_ipc = NULL;
	return true;
}

bool enqueue_thread(thread_t *t){
	t->next = NULL;
	t->prev = thread_e;
	if(thread_e != NULL){
		thread_e->next = t;
	}else{
		thread_s = t;
	}
	thread_e = t;
	return true;
}

thread_t *find_runnable(void){
	thread_t *t = thread_s;
	if(t == NULL){
		return NULL;
	}
	thread_s = t->next;
	if(thread_s != NULL){
		thread_s->prev = NULL;
	}else{
		thread_e = NULL;
	}
	return t;
}

void dequeue_thread(thread_t *t){
	thread_t *q = thread_s;
	while(q != NULL && q != t) q = q->next;
	if(q == NULL){
		return;
	}
	if(t->prev != NULL){
		t->prev->next = t->next;
	}else{
		thread_s = t->next;
	}
	if(t->next != NULL){
		t->next->prev = t->prev;
	}else{
		thread_e = t->prev;
	}
	t->next = t->prev = NULL;
}

void sched_tick(void){ // one tick goes by
	// Wake up any sleeping threads which need waking up.
	// We do this by picking threads off the sleep_q,
	// and either waking them or leaving them on the sleep_q,
	// until we get to the end. Then sleep_q contains the
	// threads which we didn't wake up.
	
	thread_t * t;
	thread_t * n = NULL;
	if(sleep_q == NULL){
		return;
	}
	if(sleep_q->next == NULL){
		if(sleep_q->sleep_till <= get_time()){
			enqueue_thread(sleep_q);
			sleep_q = NULL;
		} // else do nothing
		return;
	}
	while(sleep_q != NULL){
		t = sleep_q;
		sleep_q = sleep_q->next;
		if (t) {
			if (t->sleep_till <= get_time())
				enqueue_thread(t);
			else{
				t->next = n;
				n = t;
			}
		}
	}
	
	sleep_q = n;
}
