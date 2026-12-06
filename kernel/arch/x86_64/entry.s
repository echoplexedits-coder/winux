; WINUX 11 — kernel entry point (Limine boot protocol, x86_64)
; Limine hands control here in 64-bit mode. We install a flat-data GDT,
; switch to our own stack, then call kmain() with the requests block.

%include "kernel/arch/x86_64/limine.inc"

section .text
global kstart
extern kmain

bits 64

kstart:
    cli

    ; Our own GDT before touching segment registers.
    lgdt [gdt64.descriptor]

    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov rsp, boot_stack_top
    xor ebp, ebp

    ; Pass the requests block; kmain walks the Limine responses from it.
    mov rdi, limine_requests

    call kmain

.hang:
    cli
    hlt
    jmp .hang

section .bss
align 16
boot_stack_bottom:
    resb 16384
boot_stack_top:

section .rodata
align 16
gdt64:
    dq 0                                ; null descriptor
    dq 0x00209A0000000000               ; 64-bit code, ring 0, present
    dq 0x0000920000000000               ; data, writable

gdt64.descriptor:
    dw gdt64.gdt_end - gdt64 - 1
    dq gdt64
