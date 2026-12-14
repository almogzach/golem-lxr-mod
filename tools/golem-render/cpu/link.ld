/* QEMU mps2-an500 (Cortex-M7): code in SSRAM1, data in SSRAM2/3 and PSRAM */
MEMORY
{
  CODE (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 4M
  PSRAM (rwx): ORIGIN = 0x60000000, LENGTH = 16M
}
ENTRY(reset_handler)
SECTIONS
{
  .text : { KEEP(*(.vectors)) *(.text*) *(.itcm_text*) *(.rodata*) *(.glue_7*) KEEP(*(.init)) KEEP(*(.fini)) . = ALIGN(4);
            __init_array_start = .; KEEP(*(.init_array*)) __init_array_end = .;
            __preinit_array_start = .; __preinit_array_end = .; __fini_array_start = .; __fini_array_end = .; } > CODE
  .ARM.exidx : { *(.ARM.exidx*) } > CODE
  .data : { *(.data*) *(.dtcm) *(.ramfunc*) } > RAM
  .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(.dtcmz) *(COMMON) . = ALIGN(8); __bss_end__ = .; } > RAM
  .heap (NOLOAD) : { end = .; _end = .; __end__ = .; . = . + 0x200000; __HeapLimit = .; } > PSRAM
  __stack = ORIGIN(RAM) + LENGTH(RAM);
  _stack = __stack;
}
