//              ---- local.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

bool phys_init_first(void);
extern pointer mem_bottom; // the first page after the kernel and its modules

struct vblock {
	pointer start;
	struct vblock *next;
	size_t size;
};
void vunfree(u32 start, u32 length);
