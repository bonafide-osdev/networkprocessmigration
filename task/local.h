//              ---- local.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

bool queues_init(void);
void sched_tick(void);
thread_t *find_runnable(void);
void dequeue_thread(thread_t *t); // from whichever one it's on, if any
void pause_thread(thread_t *t);
void resume_thread(thread_t *t);
void sleep_thread(thread_t *t, time_t time); // (it isn't on a queue)
bool is_asleep(const thread_t *t);
void freeze_threads(process_t *p); // none of them run now, unless they're asking for something
void thaw_threads(process_t *p);
