//              ---- local.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

bool queues_init(void);
void sched_tick(void);
thread_t *find_runnable(void);
void dequeue_thread(thread_t *t); // if it's in the queue of those that can run
