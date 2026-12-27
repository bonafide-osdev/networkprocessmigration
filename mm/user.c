//              ---- user.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

// Each process has a map of its memory (vmc_map), with a bit for each page:
// 1 if it's in use

#define USER_PAGES ((system.u_virt_stop - system.u_virt_start) / PAGE_SIZE)

static inline bool page_used(process_t *p, size_t page){
	return (p->vmc_map[page / 32] >> (page % 32)) & 1;
}

static void set_pages(process_t *p, size_t page, size_t count, bool used){
	for(; count > 0; page++, count--){
		if(used){
			p->vmc_map[page / 32] |= 1u << (page % 32);
		}else{
			p->vmc_map[page / 32] &= ~(1u << (page % 32));
		}
	}
}

// (its pages are all 0 when they're first used, as any new ones are: so only the ones
// that are needed are ever there)
bool vus_create_map(process_t *p){
	p->vmc_map = virt_valloc((USER_PAGES / 8 + PAGE_SIZE - 1) & PAGE_MASK);
	return p->vmc_map != NULL;
}

bool check_addr(pointer address, size_t size){
	return size > 0 && address >= system.u_virt_start && address < system.u_virt_stop && size <= system.u_virt_stop - address;
}

static inline bool is_shared(process_t *p, size_t table){
	return (p->shared[table / 32] >> (table % 32)) & 1;
}

// Which pages an address range covers. false if it isn't all user memory
static bool find_pages(pointer address, size_t size, size_t *page, size_t *count){
	if(!check_addr(address, size)){
		return false;
	}
	*page = (address - system.u_virt_start) / PAGE_SIZE;
	*count = (address + (size - 1) - system.u_virt_start) / PAGE_SIZE + 1 - *page;
	return true;
}

pointer vus_alloc(size_t size){
	if(size == 0 || running_thread() == NULL){
		return 0;
	}
	process_t *p = running_proc();
	size_t wanted = (size - 1) / PAGE_SIZE + 1;
	pointer found = 0;
	while(grab_lock(&p->vmc_lock)) ;
	for(size_t page = 0, unused = 0; page < USER_PAGES; page++){
		if(page % 32 == 0){ // (look at lots of them at once, if they're all the same)
			u32 lots = p->vmc_map[page / 32];
			if(lots == 0xFFFFFFFF){
				unused = 0;
				page += 31;
				continue;
			}else if(lots == 0 && wanted - unused > 32){
				unused += 32;
				page += 31;
				continue;
			}
		}
		unused = page_used(p, page) ? 0 : unused + 1;
		if(unused == wanted){
			set_pages(p, page + 1 - wanted, wanted, true);
			found = system.u_virt_start + (page + 1 - wanted) * PAGE_SIZE;
			break;
		}
	}
	release_lock(&p->vmc_lock);
	return found;
}

bool vus_falloc(process_t *p, pointer start, size_t size){
	size_t page, count;
	if(!find_pages(start, size, &page, &count)){
		return false;
	}
	bool unused = true;
	while(grab_lock(&p->vmc_lock)) ;
	for(size_t i = 0; i < count && unused; i++){
		unused = !page_used(p, page + i);
	}
	if(unused){
		set_pages(p, page, count, true);
	}
	release_lock(&p->vmc_lock);
	return unused;
}

bool vus_free(pointer address, size_t size){
	size_t page, count;
	if(running_thread() == NULL || !find_pages(address, size, &page, &count)){
		return false;
	}
	process_t *p = running_proc();
	while(grab_lock(&p->vmc_lock)) ;
	bool used = true;
	for(size_t i = page; i < page + count && used; i++){
		used = page_used(p, i);
	}
	for(size_t table = address / SHARE_SIZE; table <= (address + (size - 1)) / SHARE_SIZE && used; table++){
		used = !is_shared(p, table); // (the other process still has these pages)
	}
	if(used){
		for(size_t i = page; i < page + count; i++){
			// (or whoever allocates it next finds this in it, still shared
			// with any other process that has it mapped)
			paging_unmap(system.u_virt_start + i * PAGE_SIZE);
		}
		set_pages(p, page, count, false);
		process_unkeep(p, address, size);
	}
	release_lock(&p->vmc_lock);
	return used;
}

#define SHARE_PAGES (SHARE_SIZE / PAGE_SIZE)

static bool all_unused(process_t *p, size_t page, size_t count){
	for(size_t i = page; i < page + count; i++){
		if(page_used(p, i)){
			return false;
		}
	}
	return true;
}

pointer vus_alloc_shared(process_t *a, process_t *b){
	pointer address = (system.u_virt_start + SHARE_SIZE - 1) & ~(pointer)(SHARE_SIZE - 1);
	for(; address < system.u_virt_stop; address += SHARE_SIZE){
		size_t page = (address - system.u_virt_start) / PAGE_SIZE;
		size_t table = address / SHARE_SIZE;
		if(all_unused(a, page, SHARE_PAGES) && all_unused(b, page, SHARE_PAGES)){
			set_pages(a, page, SHARE_PAGES, true);
			set_pages(b, page, SHARE_PAGES, true);
			a->shared[table / 32] |= 1u << (table % 32);
			b->shared[table / 32] |= 1u << (table % 32);
			return address;
		}
	}
	return 0;
}

void vus_free_shared(process_t *p, pointer address){
	size_t table = address / SHARE_SIZE;
	p->shared[table / 32] &= ~(1u << (table % 32));
	set_pages(p, (address - system.u_virt_start) / PAGE_SIZE, SHARE_PAGES, false);
}
