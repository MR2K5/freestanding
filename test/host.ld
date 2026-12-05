/* Minimal Linker Script for x86-64 Hosted Execution (Linux -nostdlib) */

ENTRY(_start)

_stack_size = 8M;
_heap_size  = 64M;

SECTIONS
{
    . = 0x400000;

    /* -------------------------------------------------------------
     * 1. Code (.text) - Read + Execute
     * ------------------------------------------------------------- */
    .text : ALIGN(4096)
    {
        *(.text .text.*)
    }

    /* -------------------------------------------------------------
     * 2. Read-Only Data & EH Tables (.rodata) - Read-Only
     * ------------------------------------------------------------- */
    .rodata : ALIGN(4096)
    {
        *(.rodata .rodata.*)
    }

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

    .init_array : ALIGN(8)
    {
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array*))
        KEEP(*(.ctors*))
        __init_array_end = .;
    }

    .fini_array : ALIGN(8)
    {
        __fini_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
        KEEP(*(.fini_array*))
        __fini_array_end = .;
    }

    /* -------------------------------------------------------------
     * 3. Writable Data (.data) & TLS - Read + Write
     * ------------------------------------------------------------- */
    .data : ALIGN(4096)
    {
        __data_start = .;
        *(.data .data.*)
        __data_end = .;
    }
    __data_load = __data_start;

    /* TLS Initialized Data Template (Loaded directly into memory) */
    .tdata  : ALIGN(16)
    {
        __tdata_start = .;
        *(.tdata .tdata.* .gnu.linkonce.td.*)
        __tdata_end = .;
    }

    /* -------------------------------------------------------------
     * 4. TLS BSS and TCB (Variant II Alignment)
     * ------------------------------------------------------------- */
    .tbss : ALIGN(16)
    {
        __tbss_start = .;
        *(.tbss .tbss.* .gnu.linkonce.tb.*)
        *(.tcommon)
        __tbss_end = .;
    }

    /* CRITICAL: Align location counter to max TLS alignment.
     * This ensures __tcb_start == tls_end in the ELF TLS equation. */
    . = ALIGN(MAX(ALIGNOF(.tdata), ALIGNOF(.tbss)));

    /* -------------------------------------------------------------
     * 5. Standard BSS, Heap, and Stack (Zero-filled by Kernel)
     * ------------------------------------------------------------- */
    .bss : ALIGN(16)
    {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    }

    .heap : ALIGN(16)
    {
        __heap_start = .;
        . += _heap_size;
        __heap_end = .;
    }

    .stack : ALIGN(16)
    {
        __stack_bottom = .;
        . += _stack_size;
        . = ALIGN(16);
        __stack_top = .;
    }
}