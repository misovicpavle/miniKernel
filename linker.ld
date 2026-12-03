OUTPUT_ARCH(riscv) /* what cpu architecture */
ENTRY(_start) /* where qemu should jump first (from boot asm)*/

MEMORY /* ram memory permissions origin and size */
{
    RAM (rwx) : ORIGIN = 0x80000000, LENGTH = 128M 
}

/* Linker deletes any code that nothing calls, so we use
KEEP() to keep our boot code 

.text is kernel code, .text.* is any inline/template functions of it
.sdata are small global variables(<8B) so they can be accessed faster
PROVIDE(sym = .) - defines a symbol only if your C/CPP Code doesnt already have it 
*/

SECTIONS
{
    /* .text is at qemu 64bit RISC-V RAM-start address */
    . = 0x80200000; /* OpenSBI is before */
    _text_start = .;

    .text : { 
        KEEP(*(.text.boot))
        *(.text .text.*) 
    }
    _text_end = .;

    .rodata : { 
        *(.rodata* .rodata.*)
        *(.srodata* .srodata.*) 
    }
    . = ALIGN(4096)

    .data : { 
        *(.data* .data.*) 
        *(.sdata* .sdata.*) 
    }
    . = ALIGN(4096)

    _bss_start = .;
    .bss : { 
        *(.sbss* .sbss.*)
        *(.bss* .bss.*)
        *(COMMON)
    }
    . = ALIGN(4096)
    _bss_end = .;

    PROVIDE(_kernel_end = .);
}

_stack_top = . + 0x10000; /* 64kB of RAM after the .bss */
_kernel_end = ALIGN(_stack_top, 0x1000); /* first free page - the frame allocator starts here */
/* 0001 0000 0000 0000 0000 */
/* stack grows downard, so .bss+64kB and then it moves
toward .bss as it allocates more ram for stack */