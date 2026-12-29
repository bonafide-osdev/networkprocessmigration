//              ---- paging.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

u32 *kernel_pd = 0x0;

#define MSR_PAT 0x277 // what a page's flags say about caching: 8 bits for each of the 8 that they can be
#define WRITE_THROUGH 8 // (a page's flag, which is the second of those. Nothing else uses it)
#define PAT_SECOND 0xFF00
#define PAT_COMBINING 0x0100 // (what that is once it's been changed)
static pointer combining_flag; // (0: this processor can't do that)

static void init_combining(void){
	if(cpuid_check_flag(16)){
		u32 low, high;
		__asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(MSR_PAT));
		__asm__ volatile("wrmsr" : : "a"((low & ~PAT_SECOND) | PAT_COMBINING), "d"(high), "c"(MSR_PAT));
		combining_flag = WRITE_THROUGH;
	}
}

bool __attribute__((section("init"))) paging_init(void){
	u32 *page_directory = (u32 *)phys_alloc_pre();
	u32 *page_table;
	u32 i = 0;

	kernel_pd = page_directory;
	write_cr3((pointer)page_directory);
	for(i=0;i<1023;i++){
		page_directory[i] = 0x0; // not present
	}
	// first 128 meg == kernel. The start of that is mapped where it is: the kernel, its modules and what the boot loader told us
	for(pointer at = 0; at < system.k_virt_start; at += PAGE_SIZE){
		if(at % 0x400000 == 0){
			page_directory[at / 0x400000] = phys_alloc_pre() | 3;
		}
		page_table = (u32 *)(page_directory[at / 0x400000] & PAGE_MASK);
		page_table[(at % 0x400000) / PAGE_SIZE] = at | 3; // oh super-visor, R/W
	}

	page_directory[31] = phys_alloc_pre() | 3; // this is where phys mem stack is stored
	page_directory[30] = phys_alloc_pre() | 3; // this is where the phys ref count is stored
	page_directory[29] = phys_alloc_pre() | 3; // this is where virt memory information is stored (ie the vmblocks)
	page_directory[1023] = (u32)page_directory | 3; // self-referenced (so we can edit pagetables)
	page_table = (u32 *)(page_directory[0] - 3);
	page_table[0] = 0x0; // this will error nicely for us (catch NULL pointers)
	page_table = (u32 *)(page_directory[31] - 3); // mem info
	page_table[0] = phys_alloc_pre() | 3; // first page of the bitmap
	for(i=1;i<1024;i++){ // dont bother with the next lot (it should auto-extent, i hope)
		page_table[i] = 0x0; // Not present
	}
	//write_cr3(kernel_pd);
	init_paging_asm();
	return true;
}

bool __attribute__((section("init"))) init_ap_paging(void){
	if(kernel_pd != 0x0){
		write_cr3((pointer)kernel_pd);
		init_paging_asm();
		init_combining();
		return true;
	}else{
		debug_printf("ERROR: kernel_pd not ready!!!!\n");
		return false;
	}
}

// This gives a pointer to a page table entry
static inline u32 * page_address(u32 dir, u32 table) {
	return (u32 *)(0xFFC00000 + PAGE_SIZE * dir + 4 * table);
}

static inline u32 * page_table_address(u32 dir){
	return (u32 *)(0xFFFFF000 + (4 * dir));
}

// Somewhere for the kernel to look at a page directory, and a page table, that aren't
// the running process's
static pointer *window[2];
#define WINDOW_DIR 0
#define WINDOW_TABLE 1

static pointer *look_at(int n, pointer page){
	pointer virt = (pointer)window[n];
	*(page_address(virt / 0x400000, (virt % 0x400000) / PAGE_SIZE)) = page | WRITABLE | PRESENT;
	resetpg(virt);
	return window[n];
}

bool __attribute__((section("init"))) paging_init_mm(void){
	int i;
	for(i = 0; i < 32; i++){
		if(!(*(page_table_address(i)) & PRESENT)){ // is there even a page table ?
			*(page_table_address(i)) = phys_alloc() | WRITABLE | PRESENT;
			__memset((void *)page_address(i,0),0,4096);
		}
	}
	write_cr3((pointer)kernel_pd);
	init_combining();
	for(i = 0; i < 2; i++){
		window[i] = virt_valloc(PAGE_SIZE);
	}
	return true;
}

// Make sure there's a page table there (mode: is it a program's ?). false: there's no memory
static bool touch_page_table(u32 idx_dir, u16 mode)
{
	if(!(*(page_table_address(idx_dir)) & PRESENT)){
		pointer table = phys_alloc();
		if(table == 0){
			return false;
		}
		*(page_table_address(idx_dir)) = table | (mode & USER_MODE) | WRITABLE | PRESENT;
		__memset((void *)page_address(idx_dir,0),0,PAGE_SIZE); // (nothing's in it)
	}
	return true;
}

bool paging_map(pointer virt, pointer phys, pointer mode){
	assert(virt % PAGE_SIZE == 0 && phys % PAGE_SIZE == 0,
		"Unaligned map %x <= %x\n", virt, phys);

	u32 idx_dir = virt / 0x400000; // which table to use
	u32 idx_table = (virt % 0x400000) / PAGE_SIZE; // which entry to use
	pointer cr3 = read_cr3();
	bool change = false;
	// (process_map maps pages in another process)
	if((mode & USER_MODE) && running_thread() != NULL && running_proc()->page_directory != 0 && cr3 != running_proc()->page_directory){
		write_cr3(running_proc()->page_directory);
		change = true;
	}
	if(!(mode & PRESENT)){
		debug_printf("mapping %x <= %x without setting PRESENT bit!!!!!\n",virt,phys);
	}
	if(!touch_page_table(idx_dir, mode)){
		if(change){
			write_cr3(cr3);
		}
		return false;
	}
	pointer old = *(page_address(idx_dir,idx_table));
	*(page_address(idx_dir,idx_table)) = phys | mode; // map in the new page
	resetpg(virt); // update the cache (probably should tell other processors about this too ....)
	// (after it's mapped: phys_init maps the reference counts with this)
	phys_reference(phys);
	if(old & PRESENT){ // was a page already mapped in
		phys_free(old & PAGE_MASK); // deals with all the ref counting
	}
	if(change){
		write_cr3(cr3);
	}
	return true;
}

bool paging_mapped(pointer virt){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / PAGE_SIZE;
	return (*(page_table_address(idx_dir)) & PRESENT) && (*(page_address(idx_dir,idx_table)) & PRESENT);
}

pointer paging_phys_addr(pointer virt){
	if(!paging_mapped(virt)){
		return 0;
	}
	return *(page_address(virt / 0x400000, (virt % 0x400000) / PAGE_SIZE)) & PAGE_MASK;
}

void paging_change_flags(pointer virt, u16 mode){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / PAGE_SIZE;
	if(*(page_table_address(idx_dir)) & PRESENT){ // is there even a page table ?
		*(page_address(idx_dir,idx_table)) = (*(page_address(idx_dir,idx_table)) & PAGE_MASK) | mode;
		resetpg(virt); // update the cache (probably should tell other processors about this too ....)
	}
}

void paging_unmap(pointer virt){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / PAGE_SIZE;
	if(*(page_table_address(idx_dir)) & PRESENT){ // is there even a page table ?
		pointer old = *(page_address(idx_dir,idx_table));
		*(page_address(idx_dir,idx_table)) = 0; // (its gone)
		resetpg(virt); // update the cache (probably should tell other processors about this too ....)
		if(old & PRESENT){ // (it can be the first page of memory)
			phys_free(old & PAGE_MASK);
		}
	}
}

bool paging_clone(pointer dest, pointer src)
{
	pointer phys = paging_phys_addr(src);
	if(phys == 0){
		return false;
	}
	pointer flags = *page_address(src / 0x400000, (src % 0x400000) / PAGE_SIZE);
	return paging_map(dest, phys, flags & (USER_MODE | WRITABLE | PRESENT));
}

pointer paging_create_table(void){
	pointer table = phys_alloc();
	if(table != 0){
		__memset(look_at(WINDOW_TABLE, table), 0, PAGE_SIZE);
	}
	return table;
}

void paging_free_table(pointer table){
	if(phys_refcount(table) == 1){ // (nothing else has it)
		const pointer *entries = look_at(WINDOW_TABLE, table);
		for(int i = 0; i < 1024; i++){
			if(entries[i] & PRESENT){
				phys_free(entries[i] & PAGE_MASK);
			}
		}
	}
	phys_free(table);
}

void paging_share_table(pointer page_directory, pointer virt, pointer table){
	pointer *entry = &look_at(WINDOW_DIR, page_directory)[virt / 0x400000];
	pointer old = *entry;
	if(table != 0){
		phys_reference(table);
		*entry = table | USER_MODE | WRITABLE | PRESENT;
	}else{
		*entry = 0;
	}
	if(read_cr3() == page_directory){
		write_cr3(page_directory); // (so that it forgets what was there)
	}
	if(old & PRESENT){
		paging_free_table(old & PAGE_MASK);
	}
}

pointer paging_create_dir(void){
	pointer page_directory = phys_alloc();
	if(page_directory == 0){
		return 0;
	}
	pointer *entries = look_at(WINDOW_DIR, page_directory);
	int i;

	// The kernel's part (the first 128 meg) is the same in all of them
	for(i = 0; i < 32; i++){
		entries[i] = *page_table_address(i);
	}
	// The rest is its own
	for(; i < 1023; i++){
		entries[i] = 0;
	}
	entries[1023] = page_directory | WRITABLE | PRESENT; // self-referenced (see paging_init)
	return page_directory;
}

pointer paging_next_page(pointer page_directory, pointer from, pointer *page, bool *read_only){
	for(u32 i = from / 0x400000; i < 1023; i++){
		const pointer table = look_at(WINDOW_DIR, page_directory)[i];
		const pointer *entries = (table & PRESENT) ? look_at(WINDOW_TABLE, table & PAGE_MASK) : NULL;
		for(u32 j = (from % 0x400000) / PAGE_SIZE; entries != NULL && j < 1024; j++){
			if(entries[j] & PRESENT){
				*page = entries[j] & PAGE_MASK;
				*read_only = !(entries[j] & WRITABLE);
				return i * 0x400000 + j * PAGE_SIZE;
			}
		}
		from = 0; // (the next table's from its start)
	}
	return 0;
}

pointer paging_next_change(pointer page_directory, pointer from, pointer *page, bool *read_only, bool all){
	while((from = paging_next_page(page_directory, from, page, read_only)) != 0){
		// (that's still looking at its table)
		pointer *entry = &window[WINDOW_TABLE][(from % 0x400000) / PAGE_SIZE];
		if(all || !(*entry & SENT) || (*entry & DIRTY)){
			*entry = (*entry & ~(pointer)DIRTY) | SENT;
			if(read_cr3() == page_directory){
				write_cr3(page_directory); // (or the processor thinks that it's marked already)
			}
			return from;
		}
		from += PAGE_SIZE;
	}
	return 0;
}

const void *paging_look(pointer page){
	return look_at(WINDOW_TABLE, page);
}

void paging_empty_dir(pointer page_directory){
	pointer *entries = look_at(WINDOW_DIR, page_directory);
	if(read_cr3() == page_directory){ // (it can be about to be freed)
		write_cr3((pointer)kernel_pd);
	}
	for(u32 i = system.u_virt_start / 0x400000; i < 1023; i++){
		pointer table = entries[i];
		entries[i] = 0;
		if(table & PRESENT){
			paging_free_table(table & PAGE_MASK);
		}
	}
}

void paging_free_dir(pointer page_directory){
	paging_empty_dir(page_directory); // (another process can have mapped something since it ended)
	phys_free(page_directory);
}

pointer paging_grab_range(pointer paddress, size_t size, bool combining){
	pointer vaddress = vus_alloc(size);
	if(vaddress == 0){
		return 0;
	}
	if(!phys_grab_range(paddress, size)){
		vus_free(vaddress, size);
		return 0;
	}
	// (it could be a device's own memory, which nobody else would be given anyway)
	const bool keep = phys_is_ram(paddress) && process_keep(running_proc(), vaddress, paddress, size);
	for(size_t i = 0; i < size; i += PAGE_SIZE){
		paging_map(vaddress + i, paddress + i, USER_MODE | WRITABLE | PRESENT | (combining ? combining_flag : 0));
		if(!keep){
			phys_free(paddress + i); // the mapping keeps it now
		}
	}
	running_proc()->tied |= tied_memory;
	return vaddress;
}

bool paging_copy_range(pointer vto, pointer vfrom, size_t size){
	if(vto % PAGE_SIZE || vfrom % PAGE_SIZE){
		return false;
	}
	for(pointer i = 0; i < size; i += PAGE_SIZE){
		volatile char *from = (volatile char *)(vfrom + i);
		char c = *from; // (page it in)
		if(!(*page_address((vfrom + i) / 0x400000, ((vfrom + i) % 0x400000) / PAGE_SIZE) & WRITABLE)){
			*from = c; // (or each would get its own copy when it's written to)
		}
		if(!paging_clone(vto + i, vfrom + i)){
			return false;
		}
	}
	return true;
}

#define PF_WRITE 2 // (these are in its error code)
#define PF_USER 4

// Give the running process a page of its own: the first it's had there, or a copy of
// one that it can't write to (part of a module, or shared with another process)
static bool user_page_in(pointer addr, u32 error){
	if(running_thread() == NULL){
		return false;
	}
	bool copies = paging_mapped(addr);
	if(copies && !(error & PF_WRITE)){
		return false;
	}
	pointer *copy = NULL;
	pointer page = phys_alloc();
	bool mapped = (page != 0);
	if(mapped && copies){
		copy = virt_valloc(PAGE_SIZE);
		mapped = (copy != NULL) && paging_map((pointer)copy, page, WRITABLE | PRESENT);
		if(mapped){
			memcpy(copy, (void *)addr, PAGE_SIZE);
		}
	}
	mapped = mapped && paging_map(addr, page, USER_MODE | WRITABLE | PRESENT);
	if(mapped && !copies){
		vus_falloc(running_proc(), addr, PAGE_SIZE); // (it might not have been allocated)
		__memset((void *)addr, 0, PAGE_SIZE);
	}
	if(copy != NULL){
		virt_free((pointer)copy);
	}
	if(page != 0){
		phys_free(page); // the mapping keeps it now
	}
	return mapped;
}

// The same for the kernel's memory (its heap, and what's known about physical memory)
static bool kernel_page_in(pointer addr, u32 error){
	if((error & PF_USER) || addr < system.k_virt_start || addr > KERNEL_END || paging_mapped(addr)){
		return false;
	}
	pointer page = phys_alloc();
	if(page == 0){
		return false;
	}
	paging_map(addr, page, WRITABLE | PRESENT);
	// (reference counts start at 0, but the boot loader leaves things in memory)
	__memset((void *)addr, 0, PAGE_SIZE);
	phys_free(page); // the mapping keeps it now
	return true;
}

void pagefault_handler(void){
	pointer cr2 = read_cr2();
	pointer addr = cr2 & PAGE_MASK; // the page that the faulting address is on
	bool users = (cr2 >= system.u_virt_start && cr2 < system.u_virt_stop);
	if(users ? user_page_in(addr, curr_stack->error) : kernel_page_in(addr, curr_stack->error)){
		return;
	}
	// a NULL pointer, or there's no memory left
	debug_printf("PF @ 0x%x { 0x%x in 0x%p }\n", cr2, curr_stack->eip, (void *)running_thread());
	program_fault();
}
