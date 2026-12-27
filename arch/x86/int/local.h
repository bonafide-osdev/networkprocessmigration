// Just a few functions for playing with the IDT
bool idt_init(void); // setups up and loads the idt (boot cpu ONLY!!!!)

// These are exported from handlers.s (and shouldn't be called directly)
void idt_set_permissions(int i, int perm);
void init_idt_asm(void);
u32 interrupt_handler(u32 stack); // called by handlers.s
void init_ap_idt(void); // just loads the already created idt (AP's run this!!)


extern void * interrupt_stack;

#define idt_enable_user_mode(i) idt_set_permissions(i, 0xE)
#define idt_enable_kernel_mode(i) idt_set_permissions(i, 0x8)
#define idt_disable(i) idt_set_permissions(i, 0)

// Play with the IRQ's (careful now)
bool pic_init(void);
void disable_pic(void); // for when the IO APIC gets the IRQs
bool pit_init(void);
bool irq_is_level(u8 irq); // does it last until the device has been dealt with ?

#define IRQS (WIRED_IRQS + MESSAGE_IRQS)
#define MESSAGE_INT 0x90 // the interrupts from here on are the IRQs that don't have a wire
extern kernel_irq_handler irq_handlers[IRQS];
extern bool use_pic;

/* apic stuff */

#define MP_FLT_SIGNATURE 0x5f504d5f

#define APIC_ID		0x20	// Local APIC ID Register				[R/W]
#define APIC_VER	0x30	// Local APIC Version Register				[R]
#define APIC_TPR	0x80	// Task Priority Regster				[R/W]
#define APIC_APR	0x90	// Arbitration Priority Register (Not on P4/Xeon)	[R]
#define APIC_PPR	0xA0	// Processor Priority Register				[R]
#define APIC_EOI	0xB0	// EOI Register						[W]
#define APIC_LDR	0xD0	// Logical Destination Register				[R/W]
#define APIC_DFR	0xE0	// Destination Format Register				bits 0-27 [R] , bits 28-31 [R/W]
#define APIC_SIVR	0xF0	// Spurious Interrupt Vector Register			bits 0-8 [R/W] , bits 9-31 [R]
#define APIC_ISR_START	0x100	// In-Service Register					[R]
#define APIC_ISR_END	0x170	// 
#define APIC_TMR_START	0x180	// Trigger Mode Register				[R]
#define APIC_TMR_END	0x1F0	// 
#define APIC_IRR_START	0x200	// Interrupt Request Register				[R]
#define APIC_IRR_END	0x270	// 
#define APIC_ESR	0x280	// Error Status Register				[R]
#define APIC_ICR1	0x300	// Interrupt Command Register 	[0-31]			[R/W]
#define APIC_ICR2	0x310	// Interrupt Command Register	[32-63]			[R/W]
#define APIC_LVT_T	0x320	// LVT Timer Register					[R/W]
#define APIC_LVT_TSR	0x330	// LVT Thermal Sensor Register (P4/Xeon only)		[R/W]
#define APIC_LVT_PMC	0x340	// LVT Performance Monitoring Counters Register (Pent Pro) [R/W]
#define APIC_LINT0	0x350	// LVT LINT0 Register					[R/W]
#define APIC_LINT1	0x360	// LVT LINT1 Register					[R/W]
#define APIC_LVT_ER	0x370	// LVT Error Register					[R/W]
#define APIC_ICR	0x380	// Initial Count Register				[R/W]
#define APIC_CCR	0x390	// Current Count Register				[R]
#define APIC_DCR	0x3E0	// Divide Configuration Register			[R/W]

struct mp_config_table {
	u32 signature;       /* "PCMP" */
	u16 table_len;     /* length of this structure */
	u8 mp_rev;         /* spec supported, 1 for 1.1 or 4 for 1.4 */
	u8 checksum;       /* checksum, all bytes add up to zero */
	char oem[8];                  /* oem identification, not null-terminated */
	char product[12];             /* product name, not null-terminated */
	void *oem_table_ptr;          /* addr of oem-defined table, zero if none */
	u16 oem_len;       /* length of oem table */
	u16 num_entries;   /* number of entries in base table */
	u32 apic;            /* address of apic */
	u16 ext_len;       /* length of extended section */
	u8 ext_checksum;   /* checksum of extended table entries */
};

struct mp_ext_pe
{
	u8 type;
	u8 apic_id;
	u8 apic_version;
	u8 cpu_flags;
	u32 signature;       /* stepping, model, family, each four bits */
	u32 feature_flags;
	u32 res1, res2;
};

struct mp_ext_ioapic
{
	u8 type;
	u8 ioapic_id;
	u8 ioapic_version;
	u8 ioapic_flags;
	u32 *addr;
};

struct mp_ext_bus
{
	u8 type;
	u8 bus_id;
	char          name[6];
};

struct mp_ext_int
{
	u8 type; // type = 3
	u8 itype; // interrupt type
	u16 flags; // flags , PO and EL
	u8 src_bus; // source bus id
	u8 src_irq; // source interrupt (from the old bus)
	u8 dest_apic; // who it gets sent to 0xFF == all
	u8 dest_intin; // which pin it gets sent to on the IO APIC
};

struct mp_flt_struct {
	u32 signature;       /* "_MP_" */
	struct mp_config_table *mpc;  /* address of mp configuration table */
	u8 mpc_len;        /* length of this structure in 16-byte units */
	u8 mp_rev;         /* spec supported, 1 for 1.1 or 4 for 1.4 */
	u8 checksum;       /* checksum, all bytes add up to zero */
	u8 mp_feature_1;   /* mp system configuration type if no mpc */
	u8 mp_feature_2;   /* imcrp */
	u8 mp_feature_3, mp_feature_4, mp_feature_5; /* reserved */
};

struct ioapic_route {
	union { struct {
		u32	vector		:  8,
			delivery_mode	:  3,	/* 000: FIXED
						 * 001: lowest prio
						 * 111: ExtINT
						 */
			dest_mode	:  1,	/* 0: physical, 1: logical */
			delivery_status	:  1,
			polarity	:  1,
			irr		:  1,
			trigger		:  1,	/* 0: edge, 1: level */
			mask		:  1,	/* 0: enabled, 1: disabled */
			__reserved_2	: 15;
		} bitfield;
		u32 whole;
	} lower;
	union {		struct { u32
					__reserved_1	: 24,
					physical_dest	:  4,
					__reserved_2	:  4;
			} physical;

			struct { u32
					__reserved_1	: 24,
					logical_dest	:  8;
			} logical;
			u32 upper;
	} dest;

} __attribute__ ((packed));

// The idt entries that the apic uses (see apic_config)
#define APIC_LINT1_INT	0xf2
#define APIC_ERROR_INT	0xf3
#define APIC_SPURIOUS_INT	0xff

extern unsigned char irq_redirect[16];

bool apic_init(void);
bool apic_init_mm(void);
bool init_ap_apic(void);
int apic_wakeup_AP_via_INIT(u8 phys_apicid,pointer start_eip); 
void boot_cpu(int cpu_idx); // boots the given cpu
bool apic_send_ipi(u8 id, u8 mode, u8 vector); // send an ipi
void apic_eoi(void); // tell the apic we are finished

bool ioapic_init(void);
void ioapic_inton(u8 irq);
void ioapic_intoff(u8 irq);

void irq_handler(u32 irq);

bool cpuid_check_flag(u8 id);

bool fpu_init(void);
void fpu_use(void); // for a thread that hasn't
void fpu_copy(const thread_t *t, task_fpu_t *to); // (it has some)
bool fpu_give(thread_t *t, const task_fpu_t *from); // (it hasn't. false: there's no memory)
void fpu_save(void);
void fpu_restore(void);
void fpu_fault(void);
