//              ---- bfos-mm.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff used by syscalls.c
// (all of it has to be in the program's part of memory)
bool check_addr(pointer address, size_t size);
pointer vus_alloc(size_t size);
void vus_free(pointer address, size_t size);
bool grab_range(pointer address, size_t size);
// Map a range of physical memory to a range of virtual memory
bool paging_map_range(pointer vaddress, pointer paddress , size_t size);
// Map a range of virtual memory in a second place
bool paging_map_vrange(pointer vto, pointer vfrom, size_t size);

pointer mm_phys_alloc(void);
void mm_phys_free(pointer page);
unsigned int mm_phys_reference(pointer page);
unsigned int mm_phys_refcount(pointer page);

bool mm_init(void);

#define PRESENT 1
#define WRITABLE 2
#define USER_MODE 4
#define ACCESSED 0x20
#define DIRTY 0x40

pointer read_cr3(void);
void write_cr3(pointer cr3);

void *mm_malloc(size_t size);
void *mm_valloc(size_t size);
void *mm_realloc(pointer address, size_t size);
void mm_free(pointer address);
bool vus_falloc(pointer start, size_t size);

// Set up paging (before there's any memory to allocate, then once there is)
bool paging_init(void);
bool paging_init_mm(void);
bool init_ap_paging(void);
// Map a page of physical memory at a virtual address
bool paging_map(pointer virt, pointer phys, pointer mode);
void paging_unmap(pointer virt);
// The physical address of a page (0 when nothing's mapped there)
pointer paging_phys_addr(pointer virt);
void paging_change_flags(pointer virt, u16 mode);
// Map the same physical page at dest that's at src, with the same flags
bool paging_clone(pointer dest, pointer src);
// Make a new page directory, and return its physical address
pointer paging_create_pd(void);


bool phys_init(void);
pointer mm_phys_alloc_pre(void);
bool mm_virt_init(void);
