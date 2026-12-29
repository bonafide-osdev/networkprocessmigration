//              ---- bfos-mm.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff used by syscalls.c
// (all of it has to be in the program's part of memory)
bool check_addr(pointer address, size_t size);
pointer vus_alloc(size_t size);
bool vus_free(pointer address, size_t size); // false: it isn't all allocated
// Get a range of physical memory that nothing else has, and where it's mapped (or 0). combining: it's a screen's
// memory, so what's written can wait, to go with what's next to it
pointer paging_grab_range(pointer paddress, size_t size, bool combining);
// Map a range of virtual memory in a second place
bool paging_copy_range(pointer vto, pointer vfrom, size_t size);

pointer phys_alloc(void);
void phys_free(pointer page);
bool phys_grab_range(pointer address, size_t size); // (free each page of it when it's done with)
unsigned int phys_reference(pointer page);
unsigned int phys_refcount(pointer page);
bool phys_is_ram(pointer page); // (one that something has. The rest are devices')
u32 phys_unused(void); // how many pages are free ?
#define SPARE_PAGES 64 // leave this many for the kernel, and whatever's running already

bool mm_init(void);

#define PRESENT 1
#define WRITABLE 2
#define USER_MODE 4
#define ACCESSED 0x20
#define DIRTY 0x40
#define SENT 0x200 // (the processor leaves this one to us: see paging_next_change)

pointer read_cr3(void);
void write_cr3(pointer cr3);

void *virt_malloc(size_t size);
void *virt_valloc(size_t size);
void *virt_realloc(pointer address, size_t size);
void virt_free(pointer address);
struct process_s;
bool vus_create_map(struct process_s *p); // for a new process
// Say that a process is using this memory. false: some of it was in use already
bool vus_falloc(struct process_s *p, pointer start, size_t size);
// SHARE_SIZE bytes that two processes (or one, twice) will share, at the same address
// in both. (vus_free can't free it)
pointer vus_alloc_shared(struct process_s *a, struct process_s *b);
void vus_free_shared(struct process_s *p, pointer address);

// Set up paging (before there's any memory to allocate, then once there is)
bool paging_init(void);
bool paging_init_mm(void);
bool init_ap_paging(void);
// Map a page of physical memory at a virtual address. false: there's no memory for that
bool paging_map(pointer virt, pointer phys, pointer mode);
void paging_unmap(pointer virt);
bool paging_mapped(pointer virt); // is there a page there ?
// The physical address of a page (0 when nothing's mapped there)
pointer paging_phys_addr(pointer virt);
void paging_change_flags(pointer virt, u16 mode);
// Map the same physical page at dest that's at src, with the same flags
bool paging_clone(pointer dest, pointer src);
// Make a new page directory, and return its physical address (0: there's no memory)
pointer paging_create_dir(void);
// The same for a page table, with nothing in it. free: once nothing else has it, nor
// what's in it
pointer paging_create_table(void);
void paging_free_table(pointer table);
// Have a page table for the SHARE_SIZE bytes at virt, in place of what's there (0: nothing)
void paging_share_table(pointer page_directory, pointer virt, pointer table);
// Look through a program's memory: which is the first page that's there, from this address on ? (0: there aren't any more)
// page is its physical address, which paging_look can show what's in. (Until the next call of either)
pointer paging_next_page(pointer page_directory, pointer from, pointer *page, bool *read_only);
const void *paging_look(pointer page);
// The same, but only those that have been written to, or mapped, since the last time that this found them. (all: every page, which is
// for the first time.) It counts as found from now on, so look at what's in it after this
pointer paging_next_change(pointer page_directory, pointer from, pointer *page, bool *read_only, bool all);
// Free everything in a page directory that's a program's, and then the page directory itself
void paging_empty_dir(pointer page_directory);
void paging_free_dir(pointer page_directory);


bool phys_init(void);
pointer phys_alloc_pre(void);
bool virt_init(void);
