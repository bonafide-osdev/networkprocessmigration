//              ---- phys.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// is copyright 2006 Henry Harrington, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"

#define BOOT_PAGES 32
#define FIXED_PAGES 6 // (what needs one however much there is: see paging_init and phys_init)
#define COUNTED 0x400000 // how much memory a page of reference counts is for (which is also what a page table maps)
static u8 boot_phys[(BOOT_PAGES + 1) * PAGE_SIZE]; // boot memory (allocated first) (the other page is for page-alignment)
static u32 boot_used; // how many of those pages are
static pointer boot_first;
static bool booting = true; // (until there's any other memory)
static pointer boot_end; // the first page after the kernel, its modules and what the boot loader told us

static void __attribute__((section("init"))) ends_at(pointer address, size_t size){
	if(address + size > boot_end){
		boot_end = address + size;
	}
}

// (paging isn't on yet, so all of that can be read, wherever it is)
bool __attribute__((section("init"))) phys_init_first(pointer *mapped){
	multiboot_add_screen();
	boot_first = ((pointer)boot_phys + PAGE_SIZE - 1) & PAGE_MASK;
	boot_used = 0; // none allocated yet
	boot_end = 0;
	ends_at((pointer)&end, 0);
	ends_at((pointer)mb_info, sizeof(multiboot_t));
	if(mb_info->flags & (1<<3)){
		ends_at((pointer)mb_info->modules, mb_info->module_count * sizeof(module_t));
		for(u32 i = 0; i < mb_info->module_count; i++){
			const module_t *m = &mb_info->modules[i];
			ends_at(m->module_end, 0);
			ends_at((pointer)m->name, strlen(m->name) + 1);
		}
	}
	boot_end = (boot_end + PAGE_SIZE - 1) & PAGE_MASK;
	// Each page table and each page of counts that it needs is one of the boot pages
	const u32 tables = (boot_end + COUNTED - 1) / COUNTED, counts = boot_end / COUNTED + 1;
	if(FIXED_PAGES + tables + counts > BOOT_PAGES){
		debug_printf("the kernel and its modules end at 0x%x, which is too much (see BOOT_PAGES)\n", boot_end);
		return false;
	}
	*mapped = tables * COUNTED;
	return true;
}

pointer phys_alloc_pre(void){
	if(boot_used < BOOT_PAGES){
		return boot_first + PAGE_SIZE * boot_used++;
	}else{
		debug_printf("PMM: sys failure\n pmm_alloc_pre has NO memory!!!\n");
		return 0;
	}
}

static volatile pointer *volatile pmm_stack = (pointer *)PMM_STACK_TOP;
static u32 *pmm_refcounter = (u32 *)PMM_REFCOUNT_BASE;
#define NOT_RAM 0x80000000 // (part of the count) it's a device's, or the first megabyte's: it's never given out

unsigned int phys_reference(pointer page)
{
//	kprintf("Referencing %x\n", page);
	return ++(pmm_refcounter[page / PAGE_SIZE]);
}

unsigned int phys_refcount(pointer page)
{
//	kprintf("%x has count %u\n", page, pmm_refcounter[page / PAGE_SIZE]);
	return pmm_refcounter[page / PAGE_SIZE] & ~NOT_RAM;
}

bool phys_is_ram(pointer page)
{
	return (pmm_refcounter[page / PAGE_SIZE] & NOT_RAM) == 0;
}

u32 phys_unused(void)
{
	return (PMM_STACK_TOP - (pointer)pmm_stack) / sizeof(pointer);
}

pointer phys_alloc(void)
{
	pointer retval;
	if(pmm_stack == (u32 *)PMM_STACK_TOP) {
		if(!booting) {
			/* No pages available */
			return 0;
		}
		retval = phys_alloc_pre();
	} else {
		retval = *pmm_stack;
		*pmm_stack = 0;
		++pmm_stack;
	}
	assert(phys_reference(retval) == 1,"phys_reference != 1");
	return retval;
}

void phys_free(pointer page)
{
	if(page % PAGE_SIZE) {
		debug_printf("Free on unaligned page %x!\n", page);
		debug_backtrace(0);
		fail();
	}
	if(phys_refcount(page) == 0) {
		debug_printf("Free on already-free page %x!\n", page);
		debug_backtrace(0);
		fail();
	}
	/* Decrement reference and free if there are no more refs */
	--pmm_refcounter[page / PAGE_SIZE];
	if(pmm_refcounter[page / PAGE_SIZE] == NOT_RAM) {
		pmm_refcounter[page / PAGE_SIZE] = 0;
	} else if(phys_refcount(page) == 0) {
		/* Warning: This is carefully written so that pagefault can allocate pages for the stack */
		*(pmm_stack-1) = *(pmm_stack-1);
		__asm__ volatile("" ::: "memory");
		--pmm_stack;
		*pmm_stack = page;
	}
}

// Give these pages a reference, if nothing has any of them. (What's RAM isn't free then)
bool phys_grab_range(pointer address, size_t size)
{
	pointer first = address / PAGE_SIZE, last = (address + (size - 1)) / PAGE_SIZE, i;
	volatile pointer *p;
	if(address % PAGE_SIZE != 0 || size == 0 || last < first) {
		return false;
	}
	/* The counts' memory might need some of these pages: so that's before looking */
	for(i = first; i <= last; i++) {
		(void)*(volatile u32 *)&pmm_refcounter[i];
	}
	for(i = first; i <= last; i++) {
		if(pmm_refcounter[i] != 0) {
			return false;
		}
	}
	for(i = first; i <= last; i++) {
		pmm_refcounter[i] = NOT_RAM | 1;
	}
	/* What's RAM is on the stack. The top one replaces it (this has looked at that one already) */
	for(p = pmm_stack; p != (pointer *)PMM_STACK_TOP; p++) {
		pointer page = *p / PAGE_SIZE;
		if(page >= first && page <= last) {
			pmm_refcounter[page] = 1;
			*p = *pmm_stack;
			*pmm_stack = 0;
			++pmm_stack;
		}
	}
	return true;
}

/* Nothing uses the RAM from here (to where the BIOS says that it ends) once the
   kernel's running: what's before it has the BIOS's data. A driver can ask for it, as
   some devices can only use memory that's low. (It can ask for the first page too:
   that's where the BIOS says what the machine has) */
#define LOW_START 0x10000
/* The first megabyte has no RAM here, but the screen's memory and the BIOS */
#define DEVICES_START 0xA0000
#define DEVICES_END 0x100000

/* These always stay in use */
static void __attribute__((section("init"))) keep(pointer address, size_t size)
{
	pointer i;
	for(i = address & PAGE_MASK; i < address + size; i += PAGE_SIZE) {
		phys_reference(i);
	}
}

bool __attribute__((section("init"))) phys_init(void)
{
	/* WARNING NOT PLATFORM INDEPENDANT REPLACE ME NOW!!!! */
	/* FIXME: Process the memory map */
	unsigned int i;
	unsigned int mem_top = (mb_info->mem_upper + 1024) * 1024;
	unsigned int low_top = (mb_info->mem_lower * 1024) & PAGE_MASK;
	
	// we need to map ourselfs in some memory
	// first PMM_REFCOUNT (paging_map counts the references), for all that's in use now and the first page that isn't.
	// (Once those have been counted there's nothing to page the rest in with, until there's a free page)
	for(i = 0; i <= boot_end / COUNTED; i++) {
		paging_map(PMM_REFCOUNT_BASE + i * PAGE_SIZE, phys_alloc_pre(), WRITABLE | PRESENT);
	}
	// now PMM_STACK
	paging_map((PMM_STACK_TOP) & 0xfffff000 , phys_alloc_pre(), WRITABLE | PRESENT );
	
	// The kernel, its modules and what's below them always stay in use
	// (or the page directory is freed, when paging_create_dir's view of it goes)
	for(i = 0; i < boot_end; i += PAGE_SIZE) {
		if(i != 0 && !(i >= LOW_START && i < low_top) && !(i >= DEVICES_START && i < DEVICES_END)) {
			phys_reference(i);
		}
	}
	/* What the boot loader told us, if that's in the first megabyte */
	keep((pointer)mb_info, sizeof(multiboot_t));
	if(mb_info->flags & (1<<3)) {
		keep((pointer)mb_info->modules, mb_info->module_count * sizeof(module_t));
		for(i = 0; i < mb_info->module_count; i++) {
			keep((pointer)mb_info->modules[i].name, strlen(mb_info->modules[i].name) + 1);
		}
	}
	for(i = boot_end; i < mem_top; i += PAGE_SIZE) {
		if(phys_refcount(i) == 0) {
			phys_reference(i);
			phys_free(i);
		}
	}
	booting = false;
	return true;
}

