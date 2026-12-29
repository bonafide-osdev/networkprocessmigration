//              ---- bfos-time.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

typedef u64 time_t;

void next_split_second(void);

#define get_time() system.time

bool time_init(void);
