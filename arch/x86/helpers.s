global init_paging_asm
global resetpg
global write_cr3
global read_cr0
global write_cr0
global clear_ts
global read_cr4
global write_cr4
global read_cr2
global read_cr3

; Switch on paging			
init_paging_asm:
	; eax is saved by gcc
	mov eax,cr0
	or eax,0x80010000	; (and the kernel mustn't write to read-only pages:
				; programs' shared ones are copied then)
	mov cr0,eax
	jmp 0x8:.blah
.blah:
	ret

; void resetpg(void * addr)
resetpg:
	mov ecx, [esp + 4]
	invlpg [ecx]
	ret

; void write_cr3(pointer cr3);
write_cr3:
	mov eax, [esp + 4]
	mov cr3, eax
	jmp 0x8:.Blah
.Blah:
	ret

; u32 read_cr0()
read_cr0:
	mov eax, cr0
	ret

; void write_cr0(u32 cr0)
write_cr0:
	mov eax, [esp + 4]
	mov cr0, eax
	ret

; void clear_ts()
clear_ts:
	clts
	ret

; u32 read_cr4()
read_cr4:
	mov eax, cr4
	ret

; void write_cr4(u32 cr4)
write_cr4:
	mov eax, [esp + 4]
	mov cr4, eax
	ret

; pointer read_cr2()
read_cr2:
	mov eax, cr2
	ret

; pointer read_cr3()
read_cr3:
	mov eax, cr3
	ret

