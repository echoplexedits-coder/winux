; WINUX 11 — IRQ stubs (vectors 32-47)
; Minimal stubs: push vector, call the generic C handler, iretq.

%macro IRQ_STUB 1
irq_stub_%1:
    push qword %1
    jmp irq_common
%endmacro

section .text
bits 64

IRQ_STUB 32
IRQ_STUB 33
IRQ_STUB 34
IRQ_STUB 35
IRQ_STUB 36
IRQ_STUB 37
IRQ_STUB 38
IRQ_STUB 39
IRQ_STUB 40
IRQ_STUB 41
IRQ_STUB 42
IRQ_STUB 43
IRQ_STUB 44
IRQ_STUB 45
IRQ_STUB 46
IRQ_STUB 47

extern irq_generic_handler
irq_common:
    ; Save volatile registers the C handler may clobber.
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11

    mov rdi, [rsp + 9*8]     ; vector (pushed by the stub)
    call irq_generic_handler

    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
    add rsp, 8               ; drop vector
    iretq

section .rodata
global irq_stub_table
irq_stub_table:
    dq irq_stub_32, irq_stub_33, irq_stub_34, irq_stub_35
    dq irq_stub_36, irq_stub_37, irq_stub_38, irq_stub_39
    dq irq_stub_40, irq_stub_41, irq_stub_42, irq_stub_43
    dq irq_stub_44, irq_stub_45, irq_stub_46, irq_stub_47
