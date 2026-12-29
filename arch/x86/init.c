//              ---- init.c ----
// this source code (making up part of the NPM kernel)
// is copyright 2006 Scott Parlane, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "bfos-all.h"
#include "local.h"
#include "int/local.h"

bool __attribute__((section("init"))) init_system(void){
	system.arch.ioapic_addr = 0x0;
	system.arch.apic_addr = 0x0;
	return true;
}

bool __attribute__((section("init"))) init_debug(void){
	debug_serial();
	return true;	
}

bool __attribute__((section("init"))) init_time(void){
	static const u32 days_to_date[12] =
	{
/*		jan  feb  mar  apr  may  jun  jul  aug  sep  oct  nov  dec  */
		0,
		31,
		31 + 28,
		31 + 28 + 31,
		31 + 28 + 31 + 30,
		31 + 28 + 31 + 30 + 31,
		31 + 28 + 31 + 30 + 31 + 30,
		31 + 28 + 31 + 30 + 31 + 30 + 31,
		31 + 28 + 31 + 30 + 31 + 30 + 31 + 31,
		31 + 28 + 31 + 30 + 31 + 30 + 31 + 31 + 30,
		31 + 28 + 31 + 30 + 31 + 30 + 31 + 31 + 30 + 31,
		31 + 28 + 31 + 30 + 31 + 30 + 31 + 31 + 30 + 31 + 30
	};

	u32 temp;

	// How many days since the start of the year 0, which was a leap year
	u32 year = date_read(9)+2000;
	u32 before = year - 1;
	u32 days = year * 365 + before / 4 - before / 100 + before / 400 + 1;
	
	u32 month = date_read(8);
	bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
	days += days_to_date[(month - 1) % 12] + ((leap && month > 2) ? 1 : 0);
	
	days += date_read(7) - 1;
	
	system.time = (u64)days*24*60*60*100;
	
	temp = (date_read(4));
	system.time += (u64)temp*60*60*100;
	
	temp = (date_read(2));
	system.time += (u64)temp*60*100;
	
	temp = (date_read(0));
	system.time += (u64)temp*100;
	
	return true;
}

bool __attribute__((section("init"))) init_int(void){
	if(!idt_init()){
		debug_printf("init_idt(): FAILED\n");
		return false;
	}
	apic_init();
	pic_init();
	return true;
}

bool __attribute__((section("init"))) init_int_mm(void){
	// Start up the PIC first, so we don't get interrupts from it
	// that were triggered before we set the APIC up.
	if (!pic_init()) {
		debug_printf("init_pic(): FAILED\n");
		return false;
	}
	if(!apic_init_mm()){
		debug_printf("init_apic(): failed\n");
		if(!pic_init()){
			debug_printf("init_pic(): FAILED\n");
			return false;
		}else{
			debug_printf("using pic instead\n");
		}
	}else{
		if(!ioapic_init()){
			debug_printf("init_ioapic(): failed");
			if(!pic_init()){
				debug_printf("init_pic(): FAILED\n");
				return false;
			}else{
				debug_printf("using pic instead\n");
			}
		}
	}
	return true;
}

bool __attribute__((section("init"))) init_task(void){
	pit_init(); // 100 times a second
	set_kernel_irq(0, timer_interrupt); // capture interrupt 0 (the timer)
	return init_tss() && fpu_init();
}
