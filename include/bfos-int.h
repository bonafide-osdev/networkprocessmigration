//              ---- bfos-int.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff needed by syscalls.h
// Wait for an IRQ (or for nothing, if there's been one since the last time). It's off
// until something first waits for it. false: it isn't one that a program can wait for
bool wait_irq( pointer irq );

typedef void (*kernel_irq_handler)(u8 irq);
bool int_init(void);
bool int_init_mm(void);

pointer syscall_do(pointer id, pointer a, pointer b, pointer c, pointer d, pointer e);

// arch specific
bool init_int(void);
bool init_int_mm(void);
void set_kernel_irq(u8 irq, kernel_irq_handler proc);
// The program that's running has done something that it can't. Only the thread that did
// it ends (so the program does, if it hasn't got any others). If it was the kernel, it stops
void program_fault(void);
void arch_syscall(void); // do the one that the running thread's registers say
