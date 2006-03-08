; Interrupt handlers, and the IDT table itself.
; All of the work apart from switching stacks is now done by the C code
; (this file doesn't care what the interrupt does).
; Every interrupt handler here is the same apart from its number, and
; every handler switches to a different task when it returns if the
; kernel decides to change tasks.

; To change tasks, the kernel has to save the value in [stack] to the
; current task's task struct, and then write the new task's kernel stack
; to [stack].


segment .text

global init_idt_asm
global init_ap_idt
global idt_set_permissions
global exit_from_kernel
global trash_idt
global syscall_return

extern stack_addr
extern kstack_lock
extern next_kstack
extern interrupt_handler

%macro do_error_code 1
	; Oh no! Some interrupts have error codes. Push something if
	; our one doesn't.
%if %1 == 0x8 || (%1 >= 0xA && %1 <= 0xE) || %1 == 0x11
	nop
	nop
%else
	push byte 0
%endif
%endmacro

do_wait_kstack:
	mov byte [0xb8000], 'w'
	mov eax, 1
	mov edx, kstack_lock
	xchg [edx], eax
	or eax,eax
	jz end_wait_kstack 
	jmp do_wait_kstack
end_wait_kstack:	
	mov byte [0xb8000], 'd'
	ret


; This thing saves the state of the task and switches to the kernel stack
%macro save_state 0
	pusha
	push ds
	push es
	push fs
	push gs

	; Use our own DS and ES
	mov ax,ss
	mov ds,ax
	mov es,ax

	; save the current stacks address (and preserve the stack)
	mov [stack_addr], esp
	; wait for a kernel stack to become avaliable
	call do_wait_kstack
	; load the kernel stack
	mov esp, [next_kstack]

%endmacro

; And this one switches back to the task stack
%macro restore_state 0
	; Don't save the kstack if the kernel doesn't want us to.
	test eax, eax
	jz .return
	; save this stacks address back into the system
	mov [next_kstack], esp
.return:
	; load the old esp
	mov esp, [stack_addr]

	; unlock the kstack
	mov eax, 0
	mov [kstack_lock], eax

	pop gs
	pop fs
	pop es
	pop ds
	popa

	add esp,8
%endmacro

; This is an array of 256 interrupt handlers, of any kind
handler_start:
%assign i 0
%rep 256
	do_error_code i
	push dword i
	jmp main_interrupt_handler
%assign i i+1
%endrep

main_interrupt_handler:
	; We'll be running on the task's kernel mode stack,
	; which means we can just save the task information on the stack
	; and it'll be kept by the kernel if it switches tasks.
	; But there's not much space, so we've got to switch to the
	; main kernel stack.
	save_state

	; Clear ebp so backtraces work...
	xor ebp, ebp
	
	; Do our stuff
	call interrupt_handler
syscall_return:
	nop
after_interrupt:
	restore_state
	
	iret

; The size of one IRQ handler
handler_size equ ($-handler_start)/256

segment .data
; Here's the actual IDT loading code
init_idt_asm:
	; Fill in the IDT
	mov ecx, 0
	mov eax, handler_start
.loop:
	; Fill in the low 16 bits
	mov [idt_table + ecx * 8 + 0], ax
	ror eax, 16
	
	; Fill in the high 16 bits
	mov [idt_table + ecx * 8 + 6], ax
	ror eax, 16

	add eax, handler_size
	; After 256 entries this'll wrap around to 0
	inc cl
	jnz .loop

	lidt [idtr]
	ret

init_ap_idt:
	lidt [idtr]
	ret

idtr:
	dw 0x7FF
	dd idt_table

align 16
; This is the interrupt handler table
idt_table:
%assign i 0
%rep 256
	dw 0
	; Start off as kernel-mode only, with the present bit unset
	dw 0x0008
	dw 0x0E00
	dw 0
%assign i i+1
%endrep

segment .text
; This one switches the permissions nybble of the interrupt
; void idt_set_permissions(u8 i, u8 perm)
idt_set_permissions:
	; Here's the interrupt number
	movzx eax, byte [esp + 4]
	; And this is the permissions byte
	movzx ecx, byte [esp + 8]

	; Get the address of the vector in the IDT
	lea eax, [idt_table + eax * 8]

	; We need to set the high 4 bits so shl by 4
	shl cl, 4
	and cl, 0xF0

	; Clear the top half
	and byte [eax + 5], 0xF

	; Set the top half
	or [eax + 5], cl
	
	ret
