//              ---- bfos-int.h ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// stuff needed by syscalls.h
// Wait for an IRQ (or for nothing, if there's been one since the last time). It's off
// until something first waits for it. false: it isn't one that a program can wait for
bool wait_irq( pointer irq );

// What a device has to write, and where, to cause an IRQ without a wire for it. (The C library has this too)
#define WIRED_IRQS 16 // those from here on are only for this
#define MESSAGE_IRQS 64
struct irq_msg {
	u64 address;
	u32 data;
	u32 zero;
};
// false: it isn't one of those, or this machine can't do it
bool irq_message( pointer irq , struct irq_msg *message );

// Random numbers (random/main.c)
void random_init(void);
// Something has happened at a time that's hard to guess, by a counter that's as fast as possible
void random_event( u8 source , u64 time );
// The clock has ticked. (That's easy to guess, and so is what always comes just after it)
void random_tick( u64 time );
// Some that came from elsewhere, and how many bits of it couldn't be guessed
void random_add( const void *data , size_t size , u32 bits );
// false: there hasn't been enough to make them from yet
#define RANDOM_MAX 256 // the most at once
bool random_bytes( u8 *to , size_t size );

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
