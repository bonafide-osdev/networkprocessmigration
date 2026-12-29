//              ---- queue.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

static thread_queue_t runnable; // the threads that can run
static thread_queue_t sleeping; // the first is the next to wake up

bool __attribute__((section("init"))) queues_init(void){
	runnable.first = runnable.last = NULL;
	sleeping.first = sleeping.last = NULL;
	debug_printf("thread_q: is ready!\n");
	return true;
}

// Put a thread in a queue, before another one that's there (NULL: at the end)
static void queue_insert(thread_queue_t *q, thread_t *t, thread_t *before){
	assert(t->queue == NULL, "thread 0x%p is on another queue", (void *)t);
	t->queue = q;
	t->next = before;
	t->prev = (before != NULL) ? before->prev : q->last;
	if(t->prev != NULL){
		t->prev->next = t;
	}else{
		q->first = t;
	}
	if(before != NULL){
		before->prev = t;
	}else{
		q->last = t;
	}
}

void dequeue_thread(thread_t *t){
	thread_queue_t *q = t->queue;
	if(q == NULL){
		return;
	}
	if(t->prev != NULL){
		t->prev->next = t->next;
	}else{
		q->first = t->next;
	}
	if(t->next != NULL){
		t->next->prev = t->prev;
	}else{
		q->last = t->prev;
	}
	t->next = t->prev = NULL;
	t->queue = NULL;
}

// (a paused one isn't on a queue, until it's resumed)
void enqueue_thread(thread_t *t){
	if(t->paused){
		t->parked = true;
	}else if(t->process->frozen && !thread_is_asking(t)){
		t->stopped = true;
	}else{
		queue_insert(&runnable, t, NULL);
	}
}

void wake_threads(thread_queue_t *q){
	while(q->first != NULL){
		thread_t *t = q->first;
		dequeue_thread(t);
		enqueue_thread(t);
	}
}

void wake_threads_first(thread_queue_t *q){
	thread_t *before = runnable.first;
	while(q->first != NULL){
		thread_t *t = q->first;
		dequeue_thread(t);
		if(t->paused || t->process->frozen){
			enqueue_thread(t); // (not until it's resumed)
		}else{
			queue_insert(&runnable, t, before);
		}
	}
}

// A process that's being copied to another machine would slow that down a lot if it's busy, as each packet needs several other
// threads to have a turn. So those come first, but it still gets one of these (in 100ths of a second) in every so many
#define COPYING_TURNS 4

thread_t *find_runnable(void){
	thread_t *t = runnable.first;
	if(t != NULL && t->process->copying && get_time() - t->process->turn < COPYING_TURNS){
		while(t != NULL && t->process->copying){
			t = t->next;
		}
		t = (t != NULL) ? t : runnable.first; // (nothing else wants to run)
	}
	if(t != NULL){
		if(t->process->copying){
			t->process->turn = get_time();
		}
		dequeue_thread(t);
	}
	return t;
}

void wait_on(thread_queue_t *q){
	queue_insert(q, running_thread(), NULL);
	switch_threads = true;
}

void sleep_thread(thread_t *t, time_t time){
	thread_t *before = sleeping.first;
	while(before != NULL && before->sleep_till <= time){
		before = before->next;
	}
	t->sleep_till = time;
	queue_insert(&sleeping, t, before);
}

void sleep_until(time_t time){
	sleep_thread(running_thread(), time);
	switch_threads = true;
}

void freeze_threads(process_t *p){
	p->frozen = true;
	for(size_t i = 0; i < p->rtc; i++){
		thread_t *t = p->thread[i];
		if(t->queue == &runnable){
			dequeue_thread(t);
			enqueue_thread(t); // (which stops it)
		}
	}
}

void thaw_threads(process_t *p){
	p->frozen = false;
	for(size_t i = 0; i < p->rtc; i++){
		thread_t *t = p->thread[i];
		if(t->stopped){
			t->stopped = false;
			enqueue_thread(t);
		}
	}
}

bool is_asleep(const thread_t *t){
	return t->queue == &sleeping;
}

void pause_thread(thread_t *t){
	t->paused = true;
	if(t->queue == &runnable){
		dequeue_thread(t);
		t->parked = true;
	}else if(t == running_thread() && t->queue == NULL){
		t->parked = true;
		switch_threads = true;
	} // (one that's waiting for something carries on with that)
}

void resume_thread(thread_t *t){
	t->paused = false;
	if(t->parked){
		t->parked = false;
		enqueue_thread(t);
	}
}

void sched_tick(void){ // one tick goes by
	// Wake up any sleeping threads which need waking up.
	while(sleeping.first != NULL && sleeping.first->sleep_till <= get_time()){
		thread_t *t = sleeping.first;
		dequeue_thread(t);
		enqueue_thread(t);
	}
}
