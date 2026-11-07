/* Minimal Linker Script for x86-64 Hosted Execution (Linux -nostdlib) */

ENTRY(_start)

_stack_size = 8M;
_heap_size  = 64M;

SECTIONS
{
    /* Standard x86-64 ELF load address */
    . = 0x400000;

    /* -------------------------------------------------------------
     * 1. Code (.text) - Read + Execute
     * ------------------------------------------------------------- */
    .text : ALIGN(4096)
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
        . = ALIGN(4);
    }

    /* -------------------------------------------------------------
     * 2. Read-Only Data & EH Tables (.rodata) - Read-Only
     * ------------------------------------------------------------- */
    .rodata : ALIGN(4096)
    {
        . = ALIGN(4);
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
    }

    /* Required for DWARF unwinding lookup table */
    .eh_frame_hdr : ALIGN(4)
    {
        __eh_frame_hdr = .;
        KEEP(*(.eh_frame_hdr))
        *(.eh_frame_hdr.*)
        __eh_frame_hdr_end = .;
    }

    .eh_frame : ALIGN(8)
    {
        __eh_frame_start = .;
        KEEP(*(.eh_frame))
        *(.eh_frame.*)
        __eh_frame_end = .;
    }

    /* Static Constructors table */
    .init_array : ALIGN(8)
    {
        . = ALIGN(4);
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array*))
        KEEP(*(.ctors*))
        __init_array_end = .;
        . = ALIGN(4);
    }

    /* Static Destructors table */
    .fini_array : ALIGN(8)
    {
        . = ALIGN(4);
        __fini_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
        KEEP(*(.fini_array*))
        __fini_array_end = .;
        . = ALIGN(4);
    }

    /* -------------------------------------------------------------
     * 3. Writable Data (.data) - Read + Write
     * ------------------------------------------------------------- */
    .data : ALIGN(16)
    {
        . = ALIGN(4);
        __data_start = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        __data_end = .;
    }

    /* On hosted, LMA == VMA (__data_load == __data_start) */
    __data_load = __data_start;

    /* TLS Initialized Data Template */
    .tdata : ALIGN(8)
    {
        __tdata_start = .;
        *(.tdata .tdata.* .gnu.linkonce.td.*)
        __tdata_end = .;
    }
    __tdata_load = LOADADDR(.tdata);

    /* -------------------------------------------------------------
     * 4. Uninitialized & BSS Memory - Demand-zeroed by Linux
     * ------------------------------------------------------------- */
    .tbss (NOLOAD) : ALIGN(16)
    {
        __tbss_start = .;
        *(.tbss .tbss.* .gnu.linkonce.tb.*)
        *(.tcommon)
        __tbss_end = .;
    }

    __tcb_start = .;
    . += 64;
    __tcb_end = .;

    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    }

    /* Static Heap buffer for TLSF (allocated in BSS) */
    .heap (NOLOAD) : ALIGN(16)
    {
        __heap_start = .;
        . += _heap_size;
        __heap_end = .;
    }

    /* Static Stack buffer (allocated in BSS) */
    .stack (NOLOAD) : ALIGN(16)
    {
        __stack_bottom = .;
        . += _stack_size;
        . = ALIGN(16);
        __stack_top = .;
    }
}