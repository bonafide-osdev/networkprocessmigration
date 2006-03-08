; This is the GDT as included by the bootloader and kernel

gdtr :
   dw gdt_end-gdt-1      ; Length of the gdt
   dd gdt                      ; physical address of gdt
gdt dd 0,0
code_gdt:                       ; Code descriptor 4Gb flat segment at 0000:0000h
   dw 0x0ffff
   dw 0x0000 
   db 0x00   
   db 0x09a  
   db 0x0cf  
   db 0x00   
data_gdt:                       ; Code descriptor 4Gb flat segment at 0000:0000h
   dw 0x0ffff
   dw 0x0000 
   db 0x00   
   db 0x092  
   db 0x0cf
   db 0x00 
code3_gdt:                       ; Code descriptor 4Gb flat segment at 0000:0000h (ring 3)
   dw 0x0ffff
   dw 0x0000 
   db 0x00   
   db 0x0Fa  
   db 0x0cf  
   db 0x00   
data3_gdt:                       ; Data descriptor 4Gb flat segment at 0000:0000h (ring 3)
   dw 0x0ffff
   dw 0x0000 
   db 0x00   
   db 0x0F2  
   db 0x0cf
   db 0x00 
tls_gdt:                         ; CPU-local storage
   dw 0xffff, 0
   db 0x00, 0x92
   db 0xcf
   db 0

; A space to hold a TSS descriptor for each processor
global tss_area
tss_area:
%rep 256
   dw 0x0ffff
   db 0x00
   db 0x00
   db 0x00   
   db 0x89  
   db 0xcf
   db 0x00 
%endrep
gdt_end:
dd 0
global tss_offset
tss_offset dd 0x30
