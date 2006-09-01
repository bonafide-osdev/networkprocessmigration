//              ---- phys.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// is copyright 2006 Henry Harrington, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

bool grab_range(pointer address, size_t size){
	debug_printf("grab_range: NOT IMPLEMENTED (0x%lx, 0x%lx)\n", address, size);
	return false;
}

u32 boot_phys[9 * 4096]; // 8 pages of boot memory (allocated first) (the other page is for page-alignment)
u8 boot_physb; // bitmap for those 8 pages
pointer boot_first;

lock phys_bitmap_lock;

bool __attribute__((section("init"))) phys_init_first(void){
	boot_first = (pointer)(((pointer)boot_phys / 4096 + 1) * 4096);	
	boot_physb = 0x0; // none allocated yet
	release_lock(&phys_bitmap_lock);

	return true;
}

pointer mm_phys_alloc_pre(void){
	short t = 0;
	if(boot_physb != 0xFF){
		while(boot_physb & (1 << (t))){
			t++;
		}
		boot_physb |= (1 << t);
		release_lock(&phys_bitmap_lock);
		return (t * 4096 + boot_first);
	}else{
		debug_printf("PMM: sys failure\n pmm_alloc_pre has NO memory!!!\n");
		return 0;
	}
}

extern char _end[];

static volatile pointer *volatile pmm_stack = (pointer *)PMM_STACK_TOP;
static u32 *pmm_refcounter = (u32 *)PMM_REFCOUNT_BASE;

unsigned int mm_phys_reference(pointer page)
{
//	kprintf("Referencing %x\n", page);
	return ++(pmm_refcounter[page / PAGE_SIZE]);
}

unsigned int mm_phys_refcount(pointer page)
{
//	kprintf("%x has count %u\n", page, pmm_refcounter[page / PAGE_SIZE]);
	return pmm_refcounter[page / PAGE_SIZE];
}

pointer mm_phys_alloc(void)
{
	pointer retval;
	if(pmm_stack == (u32 *)PMM_STACK_TOP) {
		/* No pages available */
		return 0;
	}
	retval = *pmm_stack;
	*pmm_stack = 0;
	++pmm_stack;
	assert(mm_phys_reference(retval) == 1,"mm_phys_reference != 1");
	return retval;
}

void mm_phys_free(pointer page)
{
	if(page % PAGE_SIZE) {
		debug_printf("Free on unaligned page %lx!\n", page);
		backtrace(0);
		fail();
	}
	if(mm_phys_refcount(page) == 0) {
		debug_printf("Free on already-free page %lx!\n", page);
		backtrace(0);
		fail();
	}
	/* Decrement reference and free if there are no more refs */
	--pmm_refcounter[page / PAGE_SIZE];
	if(mm_phys_refcount(page) == 0) {
		/* Warning: This is carefully written so that pagefault can allocate pages for the stack */
		*(pmm_stack-1) = *(pmm_stack-1);
		__asm__ volatile("" ::: "memory");
		--pmm_stack;
		*pmm_stack = page;
	}
}

bool phys_init(void)
{
	/* WARNING NOT PLATFORM INDEPENDANT REPLACE ME NOW!!!! */
	/* FIXME: Process the memory map */
	unsigned int i;
	unsigned int mem_top = (mb_info->mem_upper + 1024) * 1024;
	pointer mem_bottom; // the first page after the kernel and its modules
	
	// we need to map ourselfs in some memory
	// first PMM_REFCOUNT (paging_map counts the references)
	paging_map((PMM_REFCOUNT_BASE) , mm_phys_alloc_pre() , WRITABLE | PRESENT );
	// now PMM_STACK
	paging_map((PMM_STACK_TOP) & 0xfffff000 , mm_phys_alloc_pre(), WRITABLE | PRESENT );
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
	// (or the page directory is freed, when paging_create_pd's view of it goes)
	for(i = 0; i < mem_bottom; i += PAGE_SIZE) {
		mm_phys_reference(i);
	}
	for(i = mem_bottom; i < mem_top; i += 0x1000) {
		mm_phys_reference(i);
		mm_phys_free(i);
	}
	return true;
}

