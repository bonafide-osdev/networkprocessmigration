//              ---- debug.c ----
// this source code (making up part the NPM kernel)
// is copyright 2006 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

#include "all.h"
#include "local.h"

static int serial_port = 0x3F8; /* Default = COM1 */

void __attribute__((section("init"))) debug_serial(void)
{
	
	outportb(serial_port + 1 , 0);		/* Turn off interrupts */
	outportb(serial_port + 3 , 0x80);	/* SET DLAB ON */
	
	/* Set Baud rate - Divisor Latch Low Byte */
	outportb(serial_port + 0 , 0x03); /* Default = 38,400 BPS */
		
	outportb(serial_port + 1 , 0x00);	/* Set Baud rate - Divisor Latch High Byte */
	outportb(serial_port + 3 , 0x03);	/* 8 Bits, No Parity, 1 Stop Bit */
	outportb(serial_port + 2 , 0xC7);	/* FIFO Control Register */
	outportb(serial_port + 4 , 0x0B);	/* Turn on DTR, RTS, and OUT2 */
	
}

static void serial_out(char c) {
	// Wait for FIFO to clear
	unsigned i = 0;
	while(!(inportb(serial_port + 5) & 0x20) && i < 1000000) {
		__asm__ volatile("pause");
		i++;
	}
	if (i < 1000000)
		outportb(serial_port, c);
}

void debug_char(char c){
	outportb(0xe9,c);
	if(serial_port) {
		serial_out(c);
		if (c == '\n') serial_out('\r');
	}
}
