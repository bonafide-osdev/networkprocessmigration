; This is the start address for the kernel
global start
global smp_start
; The kernel is going to ignore the bootloader instead of using its
; stack and GDT
global kernel_stack

; The start of the BSS
extern edata
; One byte after the end of the BSS
extern end

; The functions we call
extern entry
extern smp_entry
extern syscall_return

extern mb_info
extern kernel_pd
extern next_kstack
extern end_cpu_bss

; OK, here comes GRUB...
HEADER_FLAGS equ 0x10007 ; (modules on pages, the memory, the screen, and the addresses are here)

segment .mb_header
multiboot_header:
dd 0x1BADB002
dd HEADER_FLAGS
dd 0 - 0x1BADB002 - HEADER_FLAGS
dd multiboot_header
dd 0x100000
dd edata
dd end
dd start
; The screen: text, unless GRUB's gfxpayload says something else (we can use both)
dd 1
dd 80
dd 25
dd 0

segment .text

; The function that gets called to start the kernel
start:
	mov [mb_info], ebx
	lgdt [gdtr]
	jmp 0x08:newgdt
smp_start:
	mov ebx, [kernel_pd]
	mov cr3, ebx
	mov ebx,cr0
	or ebx,0x80000000
	mov cr0,ebx
	lgdt [gdtr]
	jmp 0x08:newgdt
newgdt:
	mov bx, 0x10
	mov ds, bx
	mov es, bx
	mov fs, bx
	mov ss, bx

	; Set the stack, and align it to 16 bytes for efficiency
	mov esp , [next_kstack]
	and esp, 0xfffffff0

	; Set up the TLS...
	mov ebx, end_cpu_bss
	mov ecx, 5
	mov edx, gdt
	call set_gdt_base
	mov bx, 0x28
	mov gs, bx

	; Switch on the cache if it's not on already...
	mov ebx, cr0
	and ebx, 0x9fffffff
	; ...and turn on FPU exceptions as well
	or ebx, 0x20
	mov cr0, ebx
	
	; Clear ebp so backtraces work properly
	xor ebp, ebp
	
	; push a return address
	;push syscall_return
	
	; Are we the BP?
	cmp eax, 0x2badb002
	jne smp_entry

	; Set [end_cpu_bss] = end_cpu_bss as GCC expects it.
	mov dword [end_cpu_bss], end_cpu_bss
 
	jmp entry

; Set a GDT entry to some base
; Input: EAX = base, EDX = gdt address, ECX = index. Destroys EAX.
global set_gdt_base
set_gdt_base:
	mov word [edx + ecx * 8 + 2], bx
	shr ebx, 16
	mov byte [edx + ecx * 8 + 4], bl
	mov byte [edx + ecx * 8 + 7], bh
	ret

%include "arch/x86/gdt.inc"
