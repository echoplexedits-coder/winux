; WINUX 11 — exception stubs + common C trampoline (x86_64)
; Each stub pushes a synthetic error code where the CPU does not provide one,
; then calls isr_general_handler(vector, err, rip).

%macro ISR_NOERR 1
isr_stub_%1:
    push qword 0            ; synthetic error code
    push qword %1           ; vector
    jmp isr_common
%endmacro

%macro ISR_ERR   1
isr_stub_%1:
    ; CPU already pushed the error code
    push qword %1           ; vector
    jmp isr_common
%endmacro

section .text
bits 64

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR  10
ISR_ERR  11
ISR_ERR  12
ISR_ERR  13
ISR_ERR  14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR  17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_ERR  30
ISR_NOERR 31

extern isr_general_handler
isr_common:
    ; stack: [vector][err][rip][cs][rflags]...
    mov rdi, [rsp + 16]     ; vector
    mov rsi, [rsp + 8]      ; err
    mov rdx, [rsp + 24]     ; rip
    call isr_general_handler
    ; handler never returns for fatal exceptions (panics and halts)
    cli
.hang:
    hlt
    jmp .hang

section .rodata
global isr_stub_table
isr_stub_table:
    dq isr_stub_0,  isr_stub_1,  isr_stub_2,  isr_stub_3
    dq isr_stub_4,  isr_stub_5,  isr_stub_6,  isr_stub_7
    dq isr_stub_8,  isr_stub_9,  isr_stub_10, isr_stub_11
    dq isr_stub_12, isr_stub_13, isr_stub_14, isr_stub_15
    dq isr_stub_16, isr_stub_17, isr_stub_18, isr_stub_19
    dq isr_stub_20, isr_stub_21, isr_stub_22, isr_stub_23
    dq isr_stub_24, isr_stub_25, isr_stub_26, isr_stub_27
    dq isr_stub_28, isr_stub_29, isr_stub_30, isr_stub_31
