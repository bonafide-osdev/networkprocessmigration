//              ---- bfos-debug.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#define assert(expr, ...) do { \
	if (!(expr)) { \
		print("Assertion failed at %s:%d: %s ", __FILE__, __LINE__, #expr); \
		print(" " __VA_ARGS__); \
		print("\n"); backtrace(0); fail(); \
	} \
} while(0)

void init_serial(void);
int sprintf(char * buffer, const char * format, ...) __attribute__((format(printf, 2, 3)));
void print(char const *string, ...) __attribute__((format(printf, 1, 2)));
void fail(void);
void debug_char(char c);
const char *ksyms_getsym(pointer address, size_t *offset);
void backtrace(pointer ebp);
void do_print(void); // the registers, when it was interrupted
