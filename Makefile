# NPM (Network Process Migration), svn r933: a kernel of its own, with what
# depends on the processor in arch/. The kernel's parts are each in a directory
# (svn linked each into one object)
ARCH = x86
C_CODE = main.c random/main.c debug.c system.c multiboot.c time.c \
	task/task_main.c task/process.c task/queue.c task/thread.c task/move.c \
	int/int_main.c int/syscalls.c io/io_main.c \
	ip/ip_main.c ip/ipc.c ip/ipmm.c cap/cap_main.c \
	mm/mm_main.c mm/paging.c mm/phys.c mm/virt.c mm/user.c net/net_main.c net/link.c net/process.c net/hold.c net/move.c \
	$(addprefix arch/$(ARCH)/, process.c init.c debug.c cmos.c paging.c tss.c \
	int/idt.c int/fpu.c int/cpuid.c int/pic.c int/apic.c int/io_apic.c)
ASM_CODE = $(addprefix arch/$(ARCH)/, start.s helpers.s locks.s int/handlers.s)
CLEAN = kernel.bin kernel.elf kernel.elf.map ksyms.elf ksyms.elf.map ksyms.s ksyms.o

all: kernel.bin

INSTALL_BINS = kernel.bin
INSTALL_LIBS =
INSTALL_HEADERS =

# (many of the functions aren't written yet, so don't use what they're given)
CFLAGS += -Iinclude -Iarch-include/$(ARCH) -Wno-unused-parameter

include $(BUILD_HELPERS)/Makefile.common

# (backtraces follow the frame pointers, which the helpers leave out)
CFLAGS += -fno-omit-frame-pointer

# (what's in the FPU and SSE registers belongs to a program)
CFLAGS += -mgeneral-regs-only

# It's linked twice: ksyms.elf has an empty table of the kernel's functions
# (.ksyms, for backtraces), which can only be made once it's linked, and
# kernel.elf has the real one. The table goes after the code, so that no
# function moves.
ksyms.elf: $(ALL_OBJS) link.ld
	@echo Linking $(@)...
	$(Q)$(LD) --oformat elf32-i386 --no-warn-rwx-segments -o $(@) -T link.ld -Map $(@).map $(OBJECTS)

ksyms.s: ksyms.elf ksyms.awk
	@echo Making $(@)...
	$(Q)$(GPREFIX)nm -n $(<) | awk -f ksyms.awk > $(@).tmp
	$(Q)mv $(@).tmp $(@)

kernel.elf: ksyms.elf ksyms.o
	@echo Linking $(@)...
	$(Q)$(LD) --oformat elf32-i386 --no-warn-rwx-segments -o $(@) -T link.ld -Map $(@).map $(OBJECTS) ksyms.o

# A flat image: the multiboot header says where GRUB is to load it
kernel.bin: kernel.elf
	@echo Making $(@)...
	$(Q)$(OBJCOPY) -O binary $(<) $(@)
