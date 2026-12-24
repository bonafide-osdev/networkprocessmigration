//              ---- bfos-int.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff needed by syscalls.h
bool wait_irq( pointer irq );

struct thread_s;
typedef void (*kernel_irq_handler)(u8 irq);
bool int_init(void);
bool int_init_mm(void);

pointer syscall_do(pointer id, pointer a, pointer b, pointer c, pointer d, pointer e);

// arch specific
bool init_int(void);
bool init_int_mm(void);
void set_kernel_irq(u8 irq, kernel_irq_handler proc);
void set_irq(u8 irq, struct thread_s *t);
void arch_syscall(void); // do the one that the running thread's registers say
