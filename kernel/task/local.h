//              ---- local.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

bool queues_init(void);
void sched_tick(void);
struct thread *find_runnable(void);
