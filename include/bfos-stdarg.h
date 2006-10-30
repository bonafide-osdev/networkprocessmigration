//              ---- bfos-stdarg.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

/* NOTE: This is GCC specific */

typedef __builtin_va_list va_list;
#define va_start(ap,last)	__builtin_va_start(ap, last)
#define va_end(ap)		__builtin_va_end(ap)
#define va_arg(ap, type)	__builtin_va_arg(ap, type)
#define va_copy(dest, src)	__builtin_va_copy(dest, src)

static inline void outportb(unsigned short int port ,unsigned char data) {
	__asm__ volatile("outb %%al, %%dx" :: "d"(port), "a"(data));
}

static inline void outportw(unsigned short int port ,unsigned short int data) {
	__asm__ volatile("outw %%ax, %%dx" :: "d"(port), "a"(data));
}

static inline void outportl(unsigned short int port ,unsigned long int data) {
	__asm__ volatile("outl %%eax, %%dx" :: "d"(port), "a"(data));
}

static inline unsigned char inportb(unsigned short int port) {
	unsigned char result;
	__asm__ volatile("inb %%dx, %%al" : "=a"(result) : "d"(port));
	return result;
}

static inline unsigned short int inportw(unsigned short int port) {
	unsigned short int result;
	__asm__ volatile("inw %%dx, %%ax" : "=a"(result) : "d"(port));
	return result;
}

static inline unsigned long int inportl(unsigned short int port) {
	unsigned long int result;
	__asm__ volatile("inl %%dx, %%eax" : "=a"(result) : "d"(port));
	return result;
}
