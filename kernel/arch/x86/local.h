//              ---- local.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)


void debug_serial(void);
u8 cmos_read(u16 id);
u8 date_read(u8 num);

void init_paging_asm(void);
void resetpg(void * addr);
void * read_cr2(void);
void * read_cr3(void);
void write_cr3(pointer *cr3);
void pagefault_handler(void);
void touch_page_table(u32 virt, u16 mode);

extern u32 tss_offset;
bool init_tss(void);
