//              ---- queue.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

static struct thread *thread_q[finished_never + 1];
static struct thread *sleep_q;
static struct thread *wait_ipc;

bool __attribute__((section("init"))) queues_init(void){
	int i;
	for(i = 0; i <= finished_never; i++){
		thread_q[i] = NULL;
	}
	print("thread_q: is ready!\n");
	sleep_q = NULL;
	wait_ipc = NULL;
	return true;
}

bool enqueue_thread(struct thread *t, enum proc_priority pir){
	struct thread *n = thread_q[pir];
	if(n == NULL){
		thread_q[pir] = t;
		t->next = NULL;
		t->prev = NULL;
	}else{
		while(n->next != NULL) n = n->next;
		n->next = t;
		t->prev = n;
		t->next = NULL;
	}
	return true;
}

struct thread *find_runnable(void){
	int i = 0;
	struct thread *t;
	while(i <= finished_never && thread_q[i] == NULL) i++;
	if(i > finished_never){
		print("find_runnable: NONE, nothing is runnable\n");
		return NULL;
	}else{
		t = thread_q[i];
		thread_q[i] = thread_q[i]->next;
		if(thread_q[i] != NULL) thread_q[i]->prev = NULL;
	}
	return t;
}

void sched_tick(void){ // one tick goes by
	// Wake up any sleeping threads which need waking up.
	// We do this by picking threads off the sleep_q,
	// and either waking them or leaving them on the sleep_q,
	// until we get to the end. Then sleep_q contains the
	// threads which we didn't wake up.
	
	struct thread * t;
	struct thread * n = NULL;
	if(sleep_q == NULL){
		return;
	}
	if(sleep_q->next == NULL){
		if(sleep_q->sleep_till <= get_time()){
			enqueue_thread(sleep_q, sleep_q->process->priority);
			sleep_q = NULL;
		} // else do nothing
		return;
	}
	while(sleep_q != NULL){
		t = sleep_q;
		sleep_q = sleep_q->next;
		if (t) {
			if (t->sleep_till <= get_time())
				enqueue_thread(t, t->process->priority);
			else{
				t->next = n;
				n = t;
			}
		}
	}
	
	sleep_q = n;
}
