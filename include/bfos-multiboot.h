//              ---- bfos-multiboot.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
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
	u32 not_used[11]; // (the memory's map, drives, and what's only for the BIOS)
	u32 screen_low; // where the screen's memory is
	u32 screen_high;
	u32 screen_pitch; // how many bytes each row has
	u32 screen_width;
	u32 screen_height;
	u8 screen_bits; // how many each pixel has
	u8 screen_type;
	u8 pad[2]; // (multiboot's document doesn't have this, but GRUB does)
	u8 screen_colours[6]; // where red is in a pixel and how many bits it has, green, and blue
} multiboot_t;
_Static_assert(__builtin_offsetof(multiboot_t, screen_low) == 88 && __builtin_offsetof(multiboot_t, screen_colours) == 112, "it's where GRUB puts them");

#define MB_MODULES (1 << 3) // flags: it has modules
#define MB_SCREEN (1 << 12) // and the screen
#define MB_SCREEN_RGB 1 // screen_type: each pixel has its colour (and it isn't text)

typedef struct module_s {
	pointer module_start;
	pointer module_end;
	char * name;
	u32 loaded;
} module_t;

extern multiboot_t * mb_info;

// What's in the module called "screen", if GRUB has set a graphics mode. (lib's video/screen.h has it too, for programs)
struct screen_info {
	u32 size; // of this
	u32 address_low; // where the screen's memory is
	u32 address_high;
	u32 pitch; // how many bytes each row has
	u32 width;
	u32 height;
	u32 bits; // how many each pixel has
	u8 red_at, red_bits; // where red is in a pixel, and how many bits it has
	u8 green_at, green_bits;
	u8 blue_at, blue_bits;
	u8 pad[2];
};

// Add that module, if there is one. (Before paging's on)
void multiboot_add_screen(void);

void init_multiboot(void); // make use of the multiboot info

// stuff used by syscalls.c
bool module_details(pointer index, pointer name, size_t name_length, pointer module_size);
bool module_map(pointer index, pointer vaddr, size_t size);
// The different codes for images
#define STR_BFOS 0x534F4642
#define STR_APPL 0x4C505041
#define STR_KDBG 0x4742444B
