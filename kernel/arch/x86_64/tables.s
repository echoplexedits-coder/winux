; WINUX 11 — GDT/IDT flush helpers (x86_64)

section .text
bits 64

global gdt_flush
gdt_flush:
    lgdt [rdi]
    mov ax, 0x10          ; kernel data
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    push 0x08             ; kernel code
    lea rax, [rel .flush]
    push rax
    retfq
.flush:
    ret

global idt_load
idt_load:
    lidt [rdi]
    ret
