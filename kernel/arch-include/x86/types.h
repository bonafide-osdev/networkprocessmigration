typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef unsigned long long u64;

typedef signed char s8;
typedef signed short s16;
typedef signed long s32;
typedef signed long long s64;

typedef int bool;
#define true ((bool) 1)
#define false ((bool) 0)

typedef u32 pointer;
#define null ((pointer) -1)
#define NULL ((void *) 0)
typedef u32 size_t;

#define MAX_UNSIGNED 0xffffffff
#define MAX_U32 MAX_UNSIGNED
typedef u64 ptrsize_t;

// This is how a capability ID (in any cap_table) is made up
typedef union {
	u32 id;
	struct {
		unsigned index:20;   // index into the array
		unsigned version:12; // version number, incremented whenever
		                     // the capability is destroyed
	} split;
} cap_id;
