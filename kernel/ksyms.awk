# Makes the kernel's table of functions from what "nm -n" says of it, in order
# of address: for each, its address and a pointer to its name
BEGIN {
	print "; Made by ksyms.awk"
	print "section .ksyms progbits alloc noexec nowrite align=4"
	print "section .ksyms.strings progbits alloc noexec nowrite align=1"
}
$2 == "T" || $2 == "t" {
	count++
	print "section .ksyms.strings"
	print "name" count ": db \"" $3 "\", 0"
	print "section .ksyms"
	print "dd 0x" $1 ", name" count
}
END {
	if (count == 0) {
		print "ksyms.awk: no functions" > "/dev/stderr"
		exit 1
	}
}
