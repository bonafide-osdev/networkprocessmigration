//              ---- paging.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

u32 *kernel_pd = 0x0;

bool __attribute__((section("init"))) init_paging(void){
	u32 *page_directory = (u32 *)pmm_alloc_pre();
	u32 *page_table;
	u32 i = 0;

	kernel_pd = page_directory;
	write_cr3(page_directory);
	page_directory[0] = pmm_alloc_pre() | 3; // first 128 meg == kernel
	
	for(i=1;i<1023;i++){
		page_directory[i] = 0x0; // not present
	}

	page_directory[31] = pmm_alloc_pre() | 3; // this is where phys mem stack is stored
	page_directory[30] = pmm_alloc_pre() | 3; // this is where the phys ref count is stored
	page_directory[29] = pmm_alloc_pre() | 3; // this is where virt memory information is stored (ie the vblocks)
	page_directory[1023] = (u32)page_directory | 3; // self-referenced (so we can edit pagetables)
	page_table = (u32 *)(page_directory[0] - 3);
	page_table[0] = 0x0; // this will error nicely for us (catch NULL pointers)
	for(i=1;i<1024;i++){ // map the first 4meg in
		page_table[i] = (i*0x1000) | 3; // oh super-visor, R/W
	}
	page_table = (u32 *)(page_directory[31] - 3); // mem info
	page_table[0] = pmm_alloc_pre() | 3; // first page of the bitmap
	for(i=1;i<1024;i++){ // dont bother with the next lot (it should auto-extent, i hope)
		page_table[i] = 0x0; // Not present
	}
	//write_cr3(kernel_pd);
	init_paging_asm();
	return true;
}

bool __attribute__((section("init"))) init_ap_paging(void){
	if(kernel_pd != 0x0){
		write_cr3(kernel_pd);
		init_paging_asm();
		return true;
	}else{
		print("ERROR: kernel_pd not ready!!!!\n");
		return false;
	}
}

// This gives a pointer to a page table entry
static inline u32 * page_address(u32 dir, u32 table) {
	return (u32 *)(0xFFC00000 + 4096 * dir + 4 * table);
}

static inline u32 * page_table_address(u32 dir){
	return (u32 *)(0xFFFFF000 + (4 * dir));
}

bool __attribute__((section("init"))) init_paging_mm(void){
	int i;
	for(i = 0; i < 32; i++){
		if(!(*(page_table_address(i)) & PRESENT)){ // is there even a page table ?
			*(page_table_address(i)) = palloc() | WRITABLE | PRESENT;
			__memset((void *)page_address(i,0),0,4096);
		}
	}
	write_cr3(kernel_pd);
	return true;
}

void touch_page_table(u32 virt, u16 mode)
{
	u32 idx_dir = virt / 0x400000;

	if(!(*(page_table_address(idx_dir)) & PRESENT)){ // is there even a page table ?
		*(page_table_address(idx_dir)) = palloc() | (mode & USER_MODE) | WRITABLE | PRESENT; // auto-map in a page table (make sure its writeable and present, get the user_mode from what they passed as the page mode
		if (virt < KERNEL_END)
			print("PAGING: This won't work! Page tables need updating in all processes. (0x%lx)\n", virt);
__memset((void *)page_address(idx_dir,0),0,4096);
	}
}

bool map_page(pointer virt,pointer phys, pointer mode){
	assert(virt % 4096 == 0 && phys % 4096 == 0,
		"Unaligned map %lx <= %lx\n", virt, phys);

	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / 0x1000;
	u32 *cr3 = read_cr3();
	bool change = false;
	if((mode & USER_MODE) && running_thread() != NULL && running_proc()->page_directory != 0 && (pointer)cr3 != running_proc()->page_directory){
		write_cr3((u32 *)running_proc()->page_directory);
		change = true;
	}
	if(!(mode & PRESENT)){
		print("MAP_PAGE: mapping page without setting PRESENT bit!!!!!\nvirt=0x%lx,phys=0x%lx\n",virt,phys);
	}
	touch_page_table(virt, mode);
	if(!(*(page_address(idx_dir,idx_table)) & PRESENT)){  // is the page already mapped in
		// no, ok do nothing
	}else{ 
		// yes, ok un map the old page
		// pfree deals with all the ref counting
		pfree((*(page_address(idx_dir,idx_table))) & 0xFFFFF000);
	}
	*(page_address(idx_dir,idx_table)) = phys | mode; // map in the new page
	pmm_reference(phys);
	resetpg((u32 *)virt); // update the cache (probably should tell other processors about this too ....)
	if(change){
		write_cr3(cr3);
	}
	return true;
}

pointer paddr_page(u32 virt){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / 0x1000;
	if(!(*(page_table_address(idx_dir)) & PRESENT)){ // is there even a page table ?
	}else{
		return *(page_address(idx_dir,idx_table));
	}
	return (pointer)0;
}

void change_page_flags(u32 virt, u16 mode){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / 0x1000;
	if(!(*(page_table_address(idx_dir)) & PRESENT)){ // is there even a page table ?
	}else{
		*(page_address(idx_dir,idx_table)) = (*(page_address(idx_dir,idx_table)) & 0xFFFFF000) | mode; // change the flags
		resetpg((u32 *)virt); // update the cache (probably should tell other processors about this too ....)
	}
}

void unmap_page(u32 virt){
	u32 idx_dir = virt / 0x400000;
	u32 idx_table = (virt % 0x400000) / 0x1000;
	if(!(*(page_table_address(idx_dir)) & PRESENT)){ // is there even a page table ?
	}else{
		if(*(page_address(idx_dir,idx_table)) & 0xFFFFF000){
			pfree((*(page_address(idx_dir,idx_table))) & 0xFFFFF000);
		}
		*(page_address(idx_dir,idx_table)) = 0; // change the flags (ie its gone)
		resetpg((u32 *)virt); // update the cache (probably should tell other processors about this too ....)
	}
}

void copy_page(u32 dest, u32 src)
{
	u32 dest_dir = dest / 0x400000;
	u32 dest_table = (dest % 0x400000) / 0x1000;
	u32 src_dir = src / 0x400000;
	u32 src_table = (src % 0x400000) / 0x1000;
	
	if (!(*(page_table_address(src_dir)) & PRESENT))
		return;
	
	if (!(*(page_table_address(dest_dir)) & PRESENT)) {
		*(page_table_address(dest_dir)) = palloc() | USER_MODE | WRITABLE | PRESENT; // auto-map in a page table (make sure its writeable and present, get the user_mode from what they passed as the page mode
		__memset((void *)page_address(dest_dir,0),0,4096);
	}

	*page_address(dest_dir, dest_table) = *page_address(src_dir, src_table);
}

pointer create_pd(void){
	u32 *page_directory = (u32 *)palloc();
	u32 *page_directory_v = valloc(4096);
	u32 *kernel_pd_v = valloc(4096);
	int i;
	map_page((pointer)page_directory_v,(pointer)page_directory, WRITABLE | PRESENT);
	map_page((pointer)kernel_pd_v,(pointer)kernel_pd, WRITABLE | PRESENT);
	
	for(i = 0;i < 1023;i++){
		page_directory_v[i] = kernel_pd_v[i];
	}
	page_directory_v[1023] = (pointer)page_directory | WRITABLE | PRESENT;
	free((pointer)page_directory_v);
	free((pointer)kernel_pd_v);
	return (pointer)page_directory;
}

bool map_range(pointer vaddress, pointer paddress , size_t size){
	pointer i;
	if(vaddress % PAGE_SIZE || paddress % PAGE_SIZE){
		return false;
	}
	for(i = vaddress; i < (vaddress + size); i += PAGE_SIZE){
		map_page(i , paddress + (i - vaddress), USER_MODE | WRITABLE | PRESENT);
	} 
	return true;
}

bool map_vrange(pointer vto, pointer vfrom, size_t size){
	pointer i;
	if(vto % PAGE_SIZE || vfrom % PAGE_SIZE){
		return false;
	}
	for(i = vto; i < (vto + size); i += PAGE_SIZE){
		(void)*(volatile char *)(vfrom + (i - vto)); // (page it in)
		map_page(i , paddr_page(vfrom + (i - vto)) & 0xFFFFF000, USER_MODE | WRITABLE | PRESENT);
	} 
	return true;
}

void pagefault_handler(void){
	u32 cr2 = (pointer)read_cr2();

	// Get the page that the faulting address is on
	cr2 -= cr2 % 4096;

	if(cr2 == 0){ // someone used a NULL pointer
		print("PF @ 0x%lx { 0x%lx in 0x%p }\n", (pointer)read_cr2(), curr_stack->eip, (void *)running_thread());
		do_print();
		fail();
	}else if(cr2 >= 0x8000000 && cr2 < 0xFFC00000){
		// can easily map the page, cause its just user mode r/w
		//print("PF: @ 0x%lx (0x%lx) { %p }\n",cr2,paddr_page(cr2),running_thread());
		pointer old = paddr_page(cr2), page = palloc();
		if(old & PRESENT){
			// written to, but it isn't writable: part of a module (see
			// module_map). Give the process its own copy
			pointer *copy = valloc(PAGE_SIZE);
			map_page((pointer)copy, page, WRITABLE | PRESENT);
			memcpy(copy, (void *)cr2, PAGE_SIZE);
			map_page(cr2, page, USER_MODE | WRITABLE | PRESENT);
			free((pointer)copy);
		}else{
			vus_falloc(cr2, PAGE_SIZE);
			map_page(cr2, page, USER_MODE | WRITABLE | PRESENT);
			__memset((void *)cr2, 0, PAGE_SIZE);
		}
		pfree(page); // the mapping keeps it now
	}else{
		//print("PF: failed to fix 0x%x (0x%x) in %x:%x (%s) at %x (%x)\n",cr2,paddr_page(cr2), running_pt.pid, running_pt.tid, running_proc()->cap.name,
//running_thread()->kernel_stack.eip, paddr_page(running_thread()->kernel_stack.eip));
		//dump_trace(running_thread()->kernel_stack.ebp);
		if(curr_stack->eip < 0x8000000){
			pointer page = palloc();
			map_page(cr2, page, WRITABLE | PRESENT);
			// (reference counts start at 0, but the boot loader leaves
			// things in memory)
			__memset((void *)cr2, 0, PAGE_SIZE);
			pfree(page); // the mapping keeps it now
		}
		//__asm__ volatile("cli; hlt");
	}
}
