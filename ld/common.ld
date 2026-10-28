
/* Program code and inlined constants */
.text :
{
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)         /* ARM/Thumb interworking glue */
    *(.glue_7t)
    . = ALIGN(4);
} > FLASH

/* Read-only data, string literals, and RTTI descriptors */
.rodata :
{
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
} > FLASH

/* C++ Static Constructors table */
.init_array :
{
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
    KEEP(*(.init_array*))
    KEEP(*(.ctors*))
    __init_array_end = .;
    . = ALIGN(4);
} > FLASH

.fini_array : {
    . = ALIGN(4);
    __fini_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
    KEEP(*(.fini_array*))
    __init_array_end = .;
    . = ALIGN(4);
} > FLASH

/* Used by startup.cpp to copy initial values from ROM to RAM */
__data_load = LOADADDR(.data);

/* Initialized data placed in RAM, stored in FLASH */
.data :
{
    . = ALIGN(4);
    __data_start = .;
    *(.data)
    *(.data*)
    . = ALIGN(4);
    __data_end = .;
} > RAM AT > FLASH

/* TLS Initialized Data Template */
.tdata : ALIGN(4)
{
    __tdata_start = .;
    *(.tdata .tdata.* .gnu.linkonce.td.*)
    __tdata_end = .;
} > RAM AT > FLASH
__tdata_load = LOADADDR(.tdata);

/* TLS Uninitialized Data Template */
.tbss (NOLOAD) : ALIGN(4)
{
    __tbss_start = .;
    *(.tbss .tbss.* .gnu.linkonce.tb.*)
    *(.tcommon)
    __tbss_end = .;
} > RAM

/* Zero-initialized data */
.bss (NOLOAD) :
{
    . = ALIGN(4);
    __bss_start = .;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    __bss_end = .;
} > RAM

    .heap (NOLOAD) : ALIGN(8) {
    __heap_start = .;
    . += _heap_size;
    __heap_end = .;
} > RAM

/* Stack Section at top of RAM */
.stack (NOLOAD) : ALIGN(8)
{
    __stack_bottom = .;
    . += _stack_size;
    . = ALIGN(8);
    __stack_top = .;
} > RAM
