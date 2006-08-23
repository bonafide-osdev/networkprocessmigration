# NPM (Network Process Migration), svn r933: a kernel of its own, with what
# depends on the processor in kernel/arch. The kernel's parts are each in a
# directory (svn linked each into one object)
ARCH = x86
C_CODE = $(addprefix kernel/, main.c debug.c system.c multiboot.c time.c \
	task/task_main.c task/process.c task/queue.c task/thread.c \
	int/int_main.c int/syscalls.c io/io_main.c \
	ip/ip_main.c ip/ipc.c ip/ipmm.c cap/cap_main.c \
	mm/mm_main.c mm/paging.c mm/phys.c mm/virt.c net/net_main.c) \
	$(addprefix kernel/arch/$(ARCH)/, process.c init.c debug.c cmos.c paging.c tss.c \
	int/idt.c int/pic.c int/apic.c int/io_apic.c)
ASM_CODE = $(addprefix kernel/arch/$(ARCH)/, start.s helpers.s locks.s int/handlers.s)
CLEAN = testapp/testapp.o testapp/header.o kernel.bin kernel.elf kernel.elf.map \
	ksyms.elf ksyms.elf.map ksyms.s ksyms.o

all: kernel.bin testapp/testapp

INSTALL_BINS = kernel.bin testapp/testapp
INSTALL_LIBS =
INSTALL_HEADERS =

# (many of the functions aren't written yet, so don't use what they're given)
CFLAGS += -Ikernel/include -Ikernel/arch-include/$(ARCH) -Wno-unused-parameter

include $(BUILD_HELPERS)/Makefile.common

# (backtraces follow the frame pointers, which the helpers leave out)
CFLAGS += -fno-omit-frame-pointer

# It's linked twice: ksyms.elf has an empty table of the kernel's functions
# (.ksyms, for backtraces), which can only be made once it's linked, and
# kernel.elf has the real one. The table goes after the code, so that no
# function moves.
ksyms.elf: $(ALL_OBJS) kernel/link.ld
	@echo Linking $(@)...
	$(Q)$(LD) --oformat elf32-i386 --no-warn-rwx-segments -o $(@) -T kernel/link.ld -Map $(@).map $(OBJECTS)

ksyms.s: ksyms.elf kernel/ksyms.awk
	@echo Making $(@)...
	$(Q)$(GPREFIX)nm -n $(<) | awk -f kernel/ksyms.awk > $(@).tmp
	$(Q)mv $(@).tmp $(@)

kernel.elf: ksyms.elf ksyms.o
	@echo Linking $(@)...
	$(Q)$(LD) --oformat elf32-i386 --no-warn-rwx-segments -o $(@) -T kernel/link.ld -Map $(@).map $(OBJECTS) ksyms.o

# A flat image: the multiboot header says where GRUB is to load it
kernel.bin: kernel.elf
	@echo Making $(@)...
	$(Q)$(OBJCOPY) -O binary $(<) $(@)

# A program to test the kernel with (svn r935): a flat image, that starts with
# a header to say where it goes
testapp/testapp: testapp/header.o testapp/testapp.o testapp/user.ld
	@echo Linking $(@)...
	$(Q)$(LD) -T testapp/user.ld -o $(@) testapp/header.o testapp/testapp.o

testapp/%.o: testapp/%.S
	@echo Assembling $(<)...
	$(Q)$(GCC) -c $(<) -o $(@)
