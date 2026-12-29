//              ---- local.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// Find out what the boot loader left, and how much has to be mapped where it is (a multiple of 4 meg). false: it's too much
bool phys_init_first(pointer *mapped);
void vunfree(u32 start, u32 length);
