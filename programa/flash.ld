ENTRY(Reset_Handler)
MEMORY { FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 24K
         RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 2K }
_pila = 0x20000800;
SECTIONS {
  .text : { KEEP(*(.vectores)) *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .data : ALIGN(4) { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT> FLASH
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : ALIGN(4) { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /DISCARD/ : { *(.ARM.*) *(.comment) }
}
