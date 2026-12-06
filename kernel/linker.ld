/* WINUX 11 — kernel linker script (x86_64, Limine higher-half).
 * Standard Limine layout: executable mapped at 0xFFFFFFFF80000000 + file base.
 */

ENTRY(kstart)

PHDRS {
    limine_requests PT_LOAD;
    text            PT_LOAD;
    rodata          PT_LOAD;
    data            PT_LOAD;
}

SECTIONS {
    . = 0xffffffff80000000 + 0x1000; /* start at second page to avoid null page */

    .limine_requests : {
        KEEP(*(.limine_requests))
    } :limine_requests

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .text : {
        *(.text .text.*)
    } :text

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .rodata : {
        *(.rodata .rodata.*)
    } :rodata

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .data : {
        *(.data .data.*)
    } :data

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note .note.*)
        *(.comment)
    }
}
