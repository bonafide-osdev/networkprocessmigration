//              ---- bfos-net.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

typedef u32 net_id;

#define BADHOST 0x0
#define ALLHOST 0xFFFFFFFF

net_id better_host(void);
