//              ---- bfos-debug.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#define assert(expr, ...) do { \
	if (!(expr)) { \
		printf("Assertion failed at %s:%d: %s ", __FILE__, __LINE__, #expr); \
		printf(" " __VA_ARGS__); \
		printf("\n"); debug_backtrace(0); fail(); \
	} \
} while(0)

void init_serial(void);
int sprintf(char * buffer, const char * format, ...) __attribute__((format(printf, 2, 3)));
void printf(char const *string, ...) __attribute__((format(printf, 1, 2)));

// This one can be turned off
#ifdef DEBUG
#define debug_printf(...) printf(__VA_ARGS__)
#else
#define debug_printf(...) do { if(0) printf(__VA_ARGS__); } while(0)
#endif

void fail(void);
void debug_char(char c);
const char *ksyms_getsym(pointer address, size_t *offset);
void debug_backtrace(pointer ebp);
void do_print(void); // the registers, when it was interrupted
