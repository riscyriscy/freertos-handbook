ENTRY(Reset_Handler)

/* The memory map of the MPU example (Chapter 22). The first 32 KB of flash hold the vector
   table and the code of the kernel, which only privileged code may run. The system call
   entry points follow, then the rest of the code, which every task may read and run. The
   first 64 KB of RAM hold the data of the kernel, including its heap, which only
   privileged code may touch. A region of the MPU has a size that is a power of two and a
   base address that is a multiple of its size, which sets these boundaries. The start-up
   code copies _sdata to _edata, so the data of the kernel sits at the start of that range,
   with the same layout in flash and in RAM. */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 512K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
__FLASH_segment_start__ = ORIGIN(FLASH);
__FLASH_segment_end__ = ORIGIN(FLASH) + LENGTH(FLASH);
__SRAM_segment_start__ = ORIGIN(RAM);
__SRAM_segment_end__ = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .privileged_functions :
    {
        __privileged_functions_start__ = .;
        KEEP(*(.isr_vector))
        *(privileged_functions)
        . = ALIGN(4);
        __privileged_functions_used__ = .;
        ASSERT(. <= __privileged_functions_start__ + 32K, "kernel code over 32 KB");
        . = __privileged_functions_start__ + 32K;
        __privileged_functions_end__ = .;
    } > FLASH

    .freertos_system_calls :
    {
        __syscalls_flash_start__ = .;
        *(freertos_system_calls)
        . = ALIGN(4);
        __syscalls_flash_end__ = .;
    } > FLASH

    .text : { *(.text*) *(.rodata*) *(.ARM.exidx*) . = ALIGN(4); } > FLASH

    .privileged_data : AT(ALIGN(LOADADDR(.text) + SIZEOF(.text), 4))
    {
        _sdata = .;
        __privileged_data_start__ = .;
        *(privileged_data)
        . = ALIGN(4);
        __privileged_data_used__ = .;
        ASSERT(. <= __privileged_data_start__ + 64K, "kernel data over 64 KB");
        . = __privileged_data_start__ + 64K;
        __privileged_data_end__ = .;
    } > RAM
    _sidata = LOADADDR(.privileged_data);

    .data : AT(LOADADDR(.privileged_data) + SIZEOF(.privileged_data))
    {
        *(.data*) . = ALIGN(4); _edata = .;
    } > RAM
    .bss  : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
}
