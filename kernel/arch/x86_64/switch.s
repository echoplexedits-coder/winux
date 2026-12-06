; WINUX 11 — task context switch (Phase 4)
; task_switch(&save_rsp, load_rsp):
;   1. save current RSP (return address on top) into *save_rsp
;   2. adopt load_rsp
;   3. ret -> resume the target task (or enter its entry function)
; Because both directions of the switch run through this exact code, a
; returning task resumes right after the call instruction.

section .text
bits 64

global task_switch
task_switch:
    mov rax, rsp
    mov [rdi], rax     ; *save_rsp = current RSP
    mov rsp, rsi       ; adopt target stack
    ret                ; "return" into target context
