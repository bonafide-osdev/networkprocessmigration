//              ---- local.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)


void debug_serial(void);
u8 cmos_read(u16 id);
u8 date_read(u8 num);

void init_paging_asm(void);
void resetpg(pointer addr);
pointer read_cr2(void);
u32 read_cr0(void);
void write_cr0(u32 cr0);
void clear_ts(void); // let the FPU be used
u32 read_cr4(void);
void write_cr4(u32 cr4);
bool cpuid_check_flag(u8 id); // does the processor have the feature that's bit 'id' of edx ?
void cpuid_random_init(void); // start making random numbers
void cpuid_random_event(u8 irq); // a device has interrupted, so there's more to make them from
void cpuid_random_tick(void); // the clock has ticked
void pagefault_handler(void);

extern u32 tss_offset;
bool init_tss(void);
