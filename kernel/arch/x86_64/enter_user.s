; WINUX 11 — ring-3 user entry (Phase 4)
; enter_user(entry, stack_top, pml4_phys):
;   switches CR3 to the user address space, then pushes an iretq frame
;   for ring 3 (SS=RPL3 of 0x20 selector -> 0x23 style via GDT entries
;   SEL_UCODE 0x18|3=0x1B, SEL_UDATA 0x20|3=0x23) and jumps.
; Interrupts must be enabled by the caller's rflags choice (0x202).

section .text
bits 64

global enter_user
extern gdt_selectors_ok

enter_user:
    ; rdi = entry, rsi = user stack top, rdx = user PML4 (phys)
    cli
    mov cr3, rdx

    mov rcx, 0x23          ; user data selector (0x20 | 3)
    mov ss, rcx
    mov ds, rcx
    mov es, rcx
    mov fs, rcx
    mov gs, rcx

    push 0x23              ; SS
    push rsi               ; RSP
    pushfq
    pop rax
    or rax, 0x202          ; IF
    push rax               ; RFLAGS
    push 0x1B              ; CS (0x18 | 3)
    push rdi               ; RIP
    iretq
