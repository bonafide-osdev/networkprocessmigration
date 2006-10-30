//              ---- bfos-io.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)


// stuff used by syscalls.c
bool io_grab_ports( pointer start , size_t size );
bool io_release_ports( pointer start , size_t size );
