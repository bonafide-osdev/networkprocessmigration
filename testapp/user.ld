OUTPUT_FORMAT("binary")
OUTPUT_ARCH(i386)
ENTRY(_start)

SECTIONS
{
  PROVIDE (__executable_start = 0x8000000); . = 0x8000000;
  .text           :
  {
    *(.text*)
  }
  .rodata         : {
    *(.rodata*)
  }
  .data           :
  {
    *(.data*)
  }
  _edata = .; PROVIDE (edata = .);
  . = ALIGN(0x20000);
  __bss_start = .;
  .bss            :
  {
   *(.bss*)
   *(COMMON)
  }
  . = ALIGN(0x20000);
  _end = .; PROVIDE (end = .);
}
