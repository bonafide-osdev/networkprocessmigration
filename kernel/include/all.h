//              ---- all.h ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "types.h"
#include "arch.h"
#include "stdarg.h"
#include "debug.h"
#include "mem.h"
#include "locks.h"
#include "time.h"

#include "ip.h"
#include "cap.h"
#include "int.h"
#include "io.h"
#include "mm.h"
#include "task.h"
#include "net.h"

#include "system.h"

#include "multiboot.h"

extern pointer end;
extern pointer * next_kstack;

void init_idt_asm(void);
#define idt_enable_user_mode(i) idt_set_permissions(i, 0xE)
#define idt_enable_kernel_mode(i) idt_set_permissions(i, 0x8)
void idt_set_permissions(int i, int perm);

#define PAGE_SIZE 4096

#define KERNEL_END 0x8000000-1
#define KERNEL_START 0x100000
#define PHYS_MEM_INFO 0x7800000
#define VIRT_MEM_INFO 0x7400000

#define PMM_REFCOUNT_BASE PHYS_MEM_INFO
#define PMM_STACK_TOP 0x8000000-4
