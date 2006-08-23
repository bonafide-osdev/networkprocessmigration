#include "bfos-all.h"

multiboot_t * mb_info;
void unfree_page(unsigned long address);

void init_multiboot(void){
	debug(DEBUG_MULTIBOOT, "Flags = 0x%x\n",mb_info->flags);
	debug(DEBUG_MULTIBOOT, "Mem (lower = %i) (upper = %i) = %i\n",mb_info->mem_lower,mb_info->mem_upper,mb_info->mem_lower+mb_info->mem_upper);
	debug(DEBUG_MULTIBOOT, "Boot device = %i\n",mb_info->boot_device);
	debug(DEBUG_MULTIBOOT, "cmdline = '%s'\n",mb_info->cmdline);
	debug(DEBUG_MULTIBOOT, "Loaded with %i modules\n",mb_info->module_count);

	debug(DEBUG_MULTIBOOT, "Blocking memory that shouldnt be used (ie: kernel,etc)\n");
	unsigned i;
	for (i = 0x100000; i < (pointer) &end; i += 4096){
		unfree_page(i);
		system.memused++;
	}

	debug(DEBUG_MULTIBOOT, "mb_info is at %x, modules are at %x\n", mb_info, mb_info->modules);
	unfree_page((pointer)mb_info);
	unfree_page((pointer)(mb_info->modules));

	for (i = 0; i < mb_info->module_count; i++)
		for (pointer p = mb_info->modules[i].module_start;
			p < mb_info->modules[i].module_end; p += 4096)
				unfree_page(p);
}
