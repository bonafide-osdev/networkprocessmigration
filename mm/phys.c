//              ---- phys.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// is copyright 2006 Henry Harrington, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool grab_range(pointer address, size_t size){
	print("grab_range: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", address, size);
	return false;
}

u32 *phys_bitmap = (u32 *)PHYS_MEM_INFO; // we have our own block of 4meg up here
u32 boot_phys[9 * 4096]; // 8 pages of boot memory (allocated first) (the other page is for page-alignment)
u8 boot_physb; // bitmap for those 8 pages
pointer boot_first;

lock phys_bitmap_lock;

bool __attribute__((section("init"))) phys_init_first(void){
	boot_first = (pointer)(((pointer)boot_phys / 4096 + 1) * 4096);	
	boot_physb = 0x0; // none allocated yet
	system.memused = 0x0; // no pages used
	release_lock(&phys_bitmap_lock);

	return true;
}

pointer pmm_alloc_pre(void){
	short t = 0;
	if(boot_physb != 0xFF){
		while(boot_physb & (1 << (t))){
			t++;
		}
		boot_physb |= (1 << t);
		release_lock(&phys_bitmap_lock);
		return (t * 4096 + boot_first);
	}else{
		print("PMM: sys failure\n pmm_alloc_pre has NO memory!!!\n");
		return 0;
	}
}

extern char _end[];

static volatile pointer *volatile pmm_stack = (pointer *)PMM_STACK_TOP;
static u32 *pmm_refcounter = (u32 *)PMM_REFCOUNT_BASE;

unsigned int pmm_reference(pointer page)
{
//	kprintf("Referencing %x\n", page);
	return ++(pmm_refcounter[page / PAGE_SIZE]);
}

unsigned int pmm_refcount(pointer page)
{
//	kprintf("%x has count %u\n", page, pmm_refcounter[page / PAGE_SIZE]);
	return pmm_refcounter[page / PAGE_SIZE];
}

pointer palloc(void)
{
	pointer retval;
	if(pmm_stack == (u32 *)PMM_STACK_TOP) {
		/* No pages available */
		return 0;
	}
	retval = *pmm_stack;
	*pmm_stack = 0;
	++pmm_stack;
	assert(pmm_reference(retval) == 1,"pmm_reference != 1");
	return retval;
}

void pfree(pointer page)
{
	if(page % PAGE_SIZE) {
		print("Free on unaligned page %lx!\n", page);
		backtrace(0);
		fail();
	}
	if(pmm_refcount(page) == 0) {
		print("Free on already-free page %lx!\n", page);
		backtrace(0);
		fail();
	}
	/* Decrement reference and free if there are no more refs */
	--pmm_refcounter[page / PAGE_SIZE];
	if(pmm_refcount(page) == 0) {
		/* Warning: This is carefully written so that pagefault can allocate pages for the stack */
		*(pmm_stack-1) = *(pmm_stack-1);
		__asm__ volatile("" ::: "memory");
		--pmm_stack;
		*pmm_stack = page;
	}
}

pointer mem_bottom; // the first page after the kernel and its modules

bool phys_init(void)
{
	/* WARNING NOT PLATFORM INDEPENDANT REPLACE ME NOW!!!! */
	/* FIXME: Process the memory map */
	unsigned int i;
	unsigned int mem_top = (mb_info->mem_upper + 1024) * 1024;
	
	// we need to map ourselfs in some memory
	// first PMM_REFCOUNT (map_page counts the references)
	map_page((PMM_REFCOUNT_BASE) , pmm_alloc_pre() , WRITABLE | PRESENT );
	// now PMM_STACK
	map_page((PMM_STACK_TOP) & 0xfffff000 , pmm_alloc_pre(), WRITABLE | PRESENT );
	if(mb_info->flags & (1<<3) && mb_info->module_count > 0) {
		mem_bottom = ((module_t *)mb_info->modules)[mb_info->module_count - 1].module_end;
	} else {
		mem_bottom = (unsigned int)&end;
	}
	if(mem_bottom % PAGE_SIZE) {
		mem_bottom += PAGE_SIZE;
		mem_bottom -= mem_bottom % PAGE_SIZE;
	}
	
	// The kernel, its modules and what's below them always stay in use
	// (or the page directory is freed, when create_pd's view of it goes)
	for(i = 0; i < mem_bottom; i += PAGE_SIZE) {
		pmm_reference(i);
	}
	// (virt_init starts with the first of these: it frees it)
	// (the kernel's heap uses the rest of the first 4 meg, as it's mapped)
	for(i = mem_bottom + PAGE_SIZE; i < mem_top; i += 0x1000) {
		pmm_reference(i);
		if(i >= 0x400000) pfree(i);
	}
	return true;
}

