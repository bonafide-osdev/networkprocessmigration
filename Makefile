# NPM (Network Process Migration), svn r933: a kernel of its own, with what
# depends on the processor in kernel/arch. The kernel's parts are each in a
# directory (svn linked each into one object)
ARCH = x86
C_CODE = $(addprefix kernel/, main.c debug.c system.c multiboot.c time.c \
	task/task_main.c task/process.c task/queue.c task/thread.c \
	int/int_main.c int/syscalls.c io/io_main.c \
	ip/ip_main.c ip/ipc.c ip/ipmm.c cap/cap_main.c \
	mm/mm_main.c mm/paging.c mm/phys.c mm/virt.c net/net_main.c) \
	$(addprefix kernel/arch/$(ARCH)/, process.c init.c debug.c cmos.c paging.c \
	int/idt.c int/pic.c int/apic.c int/io_apic.c)
ASM_CODE = $(addprefix kernel/arch/$(ARCH)/, start.s helpers.s locks.s int/handlers.s)
CLEAN = kernel.bin kernel.elf kernel.elf.map

all: kernel.bin

INSTALL_BINS = kernel.bin
INSTALL_LIBS =
INSTALL_HEADERS =

# (many of the functions aren't written yet, so don't use what they're given)
CFLAGS += -Ikernel/include -Ikernel/arch-include/$(ARCH) -Wno-unused-parameter

include $(BUILD_HELPERS)/Makefile.common

# A flat image: the multiboot header says where GRUB is to load it
kernel.elf: $(ALL_OBJS) kernel/link.ld
	@echo Linking $(@)...
	$(Q)$(LD) --oformat elf32-i386 --no-warn-rwx-segments -o $(@) -T kernel/link.ld -Map $(@).map $(OBJECTS)

kernel.bin: kernel.elf
	@echo Making $(@)...
	$(Q)$(OBJCOPY) -O binary $(<) $(@)
