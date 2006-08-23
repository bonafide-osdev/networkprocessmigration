SECTIONS {
	. = 0x100000;
	
	/* ensure the multiboot header is at the start */
	.mb_header : {
		*(.mb_header);
	}

	.init : {
		*(init)
	}
	
	.initdata : {
		*(initdata)
	}

	einit = .;

	.text : {
		*(.text)
		*(.text.*)
	}
	
	.rodata : {
		*(.rodata)
		*(.rodata.*)
		*(.gnu.linkonce.r.*)
	}

	/* the table of functions (see the Makefile): (address, name) pairs, then
	   zeroes */
	.ksyms : {
		ksyms = . ;
		*(.ksyms)
		LONG(0);
		LONG(0);
		*(.ksyms.strings)
	}

	.data :	{
		*(.data)
		*(.data.*)
	}
	
	edata = . ;

	.bss : {
		end_cpu_bss = . ;
		/* (start.s writes its own address there) */
		. = . + 4;
		*(.bss)
		*(.bss.*)
		*(COMMON)
	}
	
	end = . ;
}
