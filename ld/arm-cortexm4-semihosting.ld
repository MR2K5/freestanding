/* Minimal Linker Script for Cortex-M4 on QEMU (lm3s6965evb memory layout) */

ENTRY(reset_handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 256K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

_stack_size = 0x2000;
_heap_size = 0x4000;

SECTIONS
{
    /* Vector table at the very beginning of Flash (0x00000000) */
    .vectors :
    {
        . = ALIGN(4);
        KEEP(*(.vectors))
        . = ALIGN(4);
    } > FLASH

    INCLUDE "common.ld"
    
    /* ARM EHABI Exception Handling Tables */
    .ARM.extab :
    {
        . = ALIGN(4);
        *(.ARM.extab* .gnu.linkonce.armextab.*)
        . = ALIGN(4);
    } > FLASH

    /* ARM EHABI Exception Index Table (Required by the base unwinder) */
    .ARM.exidx :
    {
        . = ALIGN(4);
        __arm_exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __arm_exidx_end = .;
        . = ALIGN(4);
    } > FLASH

    /* C

    /* 8-byte Thread Control Block required by ARM Variant I */
    .tcb (NOLOAD) : ALIGN(8)
    {
        __main_tcb = .;
        . += 8;
    } > RAM

    

    /* Discard standard C library metadata and debug frames that conflict with EHABI */
    /DISCARD/ :
    {
        *(.ARM.attributes)
        *(.comment)
    }

/* Debug sections */


}

