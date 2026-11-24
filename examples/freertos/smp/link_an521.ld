ENTRY(Reset_Handler)

/* The memory of the SMP example on mps2-an521, used through its secure addresses: code in
   SSRAM1, data in SSRAM2. Core 0 starts from the vector table at 0x10000000, where the
   subsystem looks at reset. Core 1 starts from the second table, whose address the first
   core writes to INITSVTOR1. Each core has its own main stack at the top of RAM. */

MEMORY
{
    CODE (rx)  : ORIGIN = 0x10000000, LENGTH = 1M
    RAM  (rwx) : ORIGIN = 0x38000000, LENGTH = 1M
}

_estack0 = ORIGIN(RAM) + LENGTH(RAM);
_estack1 = _estack0 - 4K;

SECTIONS
{
    .isr_vector0 : { KEEP(*(.isr_vector0)) } > CODE
    .isr_vector1 ALIGN(512) : { KEEP(*(.isr_vector1)) } > CODE
    .text : { *(.text*) *(.rodata*) *(.ARM.exidx*) . = ALIGN(4); } > CODE

    _sidata = LOADADDR(.data);
    .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > CODE
    .bss  : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
