//              ---- mm.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff used by syscalls.c
// (all of it has to be in the program's part of memory)
bool check_addr(pointer address, size_t size);
pointer vus_alloc(size_t size);
void vus_free(pointer address, size_t size);
bool grab_range(pointer address, size_t size);
bool map_range(pointer vaddress, pointer paddress , size_t size);
bool map_vrange(pointer vto, pointer vfrom, size_t size);

pointer palloc(void);
void pfree(pointer page);
unsigned int pmm_reference(pointer page);
unsigned int pmm_refcount(pointer page);

bool mm_init(void);

#define PRESENT 1
#define WRITABLE 2
#define USER_MODE 4
#define ACCESSED 0x20
#define DIRTY 0x40

void * read_cr3(void);
void write_cr3(pointer *cr3);

void *malloc(size_t size);
void *valloc(size_t size);
void free(pointer address);
pointer vusalloc(size_t size);
bool vus_falloc(pointer start, size_t size);
bool map_page(pointer virt, pointer phys, pointer flags);
void unmap_page(u32 virt);
pointer paddr_page(u32 virt);
void change_page_flags(u32 virt, u16 mode);
void copy_page(u32 dest, u32 src);
pointer create_pd(void);



bool phys_init(void);
pointer pmm_alloc_pre(void);
bool virt_init(void);
bool init_paging_mm(void);
bool init_paging(void);
bool init_ap_paging(void);
