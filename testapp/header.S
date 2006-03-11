.long 0x12345678		# Magic
.long __executable_start	# Load address
.long _edata			# Text/data end
.long __bss_start		# BSS start
.long _end			# BSS end
.long _start			# Entry point
