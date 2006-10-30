//              ---- bfos-multiboot.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

typedef struct elf_section_header_table_s {
	u32 num;
	u32 size;
	u32 addr;
	u32 shndx;
} elf_section_header_table_t;

struct module_s;

typedef struct multiboot_s {
	u32 flags;
	u32 mem_lower;
	u32 mem_upper;
	u32 boot_device;
	char * cmdline;
	u32 module_count;
	struct module_s * modules;
	elf_section_header_table_t elf_sec;
	// And some other stuff we don't care about yet
} multiboot_t;

typedef struct module_s {
	pointer module_start;
	pointer module_end;
	char * name;
	u32 loaded;
} module_t;

extern multiboot_t * mb_info;

void init_multiboot(void); // make use of the multiboot info

// stuff used by syscalls.c
bool module_details(pointer index, pointer name, size_t name_length, pointer module_size);
bool module_map(pointer index, pointer vaddr, size_t size);
// The different codes for images
#define STR_BFOS 0x534F4642
#define STR_APPL 0x4C505041
#define STR_KDBG 0x4742444B
