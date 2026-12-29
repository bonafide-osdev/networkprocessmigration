//              ---- apic.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "../local.h"
#include "local.h"

volatile u32 *local_apic = (u32 *)0; // base address of the local apic chip (in physical mem)
struct mp_flt_struct *mp_config; // stores info about multi-processor stuff
unsigned char irq_redirect[16];

static inline void apic_write(u32 offset,u32 value){
	local_apic[offset/4] = value;
}

static inline u32 apic_read(u32 offset){
	return local_apic[offset/4];
}

// (this is asked all the time, and it takes long to ask the apic: so once each processor
// has its own TSS, which one it's using says)
u32 my_cpu_id(void){
	u32 tss;
	__asm__ volatile("str %0" : "=r"(tss));
	if((tss & 0xFFFF) != 0)
		return ((tss & 0xFFFF) - tss_offset) / 8;
	if((pointer)local_apic < KERNEL_END && (pointer)local_apic != 0x0)
		return ((apic_read(0x20)) >> 24);
	else
		return 0;
}

static u32 __attribute__((section("init"))) *apic_probe(pointer base,pointer limit){ // check for the magical signature
	u32 *ptr;

	for (ptr = (u32 *) base; (pointer) ptr < limit; ptr++) {
		if (*ptr == MP_FLT_SIGNATURE) {
			return ptr;
		}
	}
	return 0;
}

static bool __attribute__((section("init"))) apic_find(void){ // find the apic's mem address and set local_apic
	// really should be using cpuid to find this but what the hell
	if((mp_config=(struct mp_flt_struct *)apic_probe(0xf0000,0x100000))!=0 ||
	   (mp_config=(struct mp_flt_struct *)apic_probe(0x9f000,0xa0000))!=0) {
		local_apic = (void *)mp_config->mpc->apic;
		debug_printf("APIC is at 0x%x\n (found with 0x%x->0x%x->apic)\n",(pointer)local_apic,(unsigned int)mp_config->mpc,(u32)mp_config);
		return true;
	}
	return false;
}

static void __attribute__((section("init"))) apic_config(void){ // setup the apic just how we like it
	idt_enable_kernel_mode(APIC_LINT1_INT);
	idt_enable_kernel_mode(APIC_ERROR_INT);
	idt_enable_kernel_mode(APIC_SPURIOUS_INT);
	for(int i = 0; i < MESSAGE_IRQS; i++){
		idt_enable_kernel_mode(MESSAGE_INT + i);
	}
	apic_write(APIC_SIVR, 0x100 | APIC_SPURIOUS_INT); // enable the apic and connect to its idt entry

	// apic_write(APIC_LVT_T, 0xf0); // connects the timer to 0xf0 (we dont use this yet)
	apic_write(APIC_LINT0, 0x700); // LINT0 is the PIC (ExtINT: it gives the idt entry)
	
	apic_write(APIC_LINT1, APIC_LINT1_INT); // connect LINT1 to its idt entry
	
	apic_write(APIC_LVT_ER, APIC_ERROR_INT); // connect error to its idt entry
}

bool apic_send_ipi(u8 id, u8 mode, u8 vector){
	int i;
	if(apic_read(APIC_ICR1) & 0x1000){
		debug_printf("ERROR: previous send not complete");
	}
	apic_write(APIC_ICR2, (id << 24)); // set the destination
	apic_write(APIC_ICR1, 0x4000 | ((mode & 0xf) << 8) | (vector & 0xff)); // set the data
	i = 0;
	while((apic_read(APIC_ICR1) & 0x1000) && (i < 1000)){ i++; }; // wait for it to finish, give up eventualy tho
	return ((apic_read(APIC_ICR1) & 0x1000) ? false : true); // did it fail (still delivering) or succeed ?
}

void apic_eoi(void){
	if(!local_apic) return;
	apic_write(APIC_EOI, 0);
}

static void __attribute__((section("init"))) apic_setup_devs(void){
	int i;
	struct mp_config_table *mpc = (struct mp_config_table *)mp_config->mpc;
	u8 *ptr;
	struct mp_ext_pe *mp_pe;
	struct mp_ext_ioapic *mp_ioapic;
	struct mp_ext_bus *mp_bus;
	struct mp_ext_int *mp_extint;
	debug_printf("There is %i entries\n",mp_config->mpc->num_entries);
	ptr = (u8 *) ((u32) mpc + sizeof (struct mp_config_table));
	system.arch.apic_addr = mpc->apic;
	system.cpu_count = 1;

	// Set up the redirection here as well.
	for(i = 0; i < 16; i++) irq_redirect[i] = i;
	// Find the name of the ISA bus.
	int isa_bus = -1;
	for(i = 0; i < mpc->num_entries; i++) {
		switch(*ptr) {
			case 0: ptr += 20; break;
			case 1:
				mp_bus = (struct mp_ext_bus *)ptr;
				if (mp_bus->name[0] == 'I' && mp_bus->name[1] == 'S' &&
				    mp_bus->name[2] == 'A')
						isa_bus = mp_bus->bus_id;
				ptr += 8;
				break;
			default: ptr += 8;
		}
	}

	if (isa_bus == -1)
		debug_printf("Couldn't find ISA bus.\n");
	else
		debug_printf("ISA bus is 0x%x\n", isa_bus);

	ptr = (u8 *) ((u32) mpc + sizeof (struct mp_config_table));
	for(i=0;i<mpc->num_entries;i++){
		if(*ptr == 0){ // its a cpu entry
			mp_pe = (struct mp_ext_pe *)ptr;
			if((mp_pe->cpu_flags & 0x01)==1){ // make sure she's really there (0x02 means she's me)
				if(!(mp_pe->cpu_flags & 0x02)){
					system.cpu[system.cpu_count].apic_id = mp_pe->apic_id;
					system.cpu[system.cpu_count].current_t = NULL;
					system.cpu_count++;
				}else{
					system.cpu[0].apic_id = mp_pe->apic_id;
					system.cpu[0].current_t = NULL;
				}
				debug_printf("CPU%i: apic_id %x apic_ver %x cpu_info %x\n",(mp_pe->cpu_flags & 0x2) ? 0 : (system.cpu_count - 1),mp_pe->apic_id,mp_pe->apic_version,mp_pe->cpu_flags);
			}
			ptr += 20;
		}else if(*ptr == 1){ // its a BUS
			mp_bus = (struct mp_ext_bus *)ptr;
			debug_printf("BUS: id %i \n", mp_bus->bus_id);
			ptr += 8;
		}else if(*ptr == 2){ // its a IO_APIC
			mp_ioapic = (struct mp_ext_ioapic *)ptr;
			if((mp_ioapic->ioapic_flags & 0x01)==1){
				system.arch.ioapic_addr = (pointer)mp_ioapic->addr;
				debug_printf("IOAPIC: id %i ver: %i addr %p\n", mp_ioapic->ioapic_id,mp_ioapic->ioapic_version,mp_ioapic->addr);
			}
			ptr += 8;
		}else if(*ptr == 3){ // its an IO_INT
			mp_extint = (struct mp_ext_int *)ptr;
			if (mp_extint->src_bus == isa_bus && mp_extint->src_irq < 16)
				irq_redirect[mp_extint->src_irq] = mp_extint->dest_intin;
			ptr += 8;
		}else if(*ptr == 4){ // its a LOCAL_INT
			debug_printf("LOCAL_INT (%i)\n",*(ptr + 4));
			ptr += 8;
		}else{ // something else
			debug_printf("Unknown!!!!! (%i)\n",*ptr);
			ptr += 8;
		}
	}
}

int __attribute__((section("init"))) apic_wakeup_AP_via_INIT(u8 phys_apicid,pointer start_eip){
	bool send_status = false;

	debug_printf("Asserting INIT\n");

	send_status = apic_send_ipi(phys_apicid,0x5,0x0); // send out INIT to phys_apicid
	// sleep 10ms here (well we should, but oh well)

	send_status = apic_send_ipi(phys_apicid,0x6,start_eip >> 12); // send out the startup
	// sleep 200ms here (well we should, but hay its ok bochs dont mind)
	send_status = apic_send_ipi(phys_apicid,0x6,start_eip >> 12); // do it again
	// sleep 200ms here (again, i cant be bothered)
	// should retry if this fails
	debug_printf("After Startup\n");
	return send_status;
}

bool __attribute__((section("init"))) apic_init(void){
	if(!cpuid_check_flag(9) || !apic_find()){ // (the BIOS can say that there's one when it's off)
		debug_printf("No APIC found so SMP will be broken if we carry on\n");
		return false;
	}
	// local_apic is now set so we can user apic_read/write
	apic_config(); // setup the apic
	return true;
}

bool __attribute__((section("init"))) apic_init_mm(void){
	u32 temp;
	if(!local_apic){
		return false;
	}
	// One for each apic_id there could be. (It's in use as soon as system.cpu
	// points to it, even by the page faults that map its memory.)
	arch_cpu_t *cpu = virt_malloc(256 * sizeof(arch_cpu_t));
	memset(cpu, 0, 256 * sizeof(arch_cpu_t));
	cpu[my_cpu_id()] = system.cpu[my_cpu_id()];
	system.cpu = cpu;
	temp = (pointer)local_apic;
	local_apic = (void *)virt_valloc(4096); // allocate 1 page
	paging_map((pointer)local_apic, temp, WRITABLE | PRESENT);
	debug_printf("APIC: ready, moving to configure the devices\n");
	apic_setup_devs(); // setup the apic devices (CPU's, IOAPIC's, BUS's, etc)
	return true;
}

bool __attribute__((section("init"))) init_ap_apic(void){
	apic_config(); // setup the apic
	return true;
}
