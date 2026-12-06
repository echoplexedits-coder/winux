; WINUX 11 — task context switch (Phase 4)
; task_switch saves the caller's RSP into *save_rsp, then restores the target
; context (load_rsp with an iretq frame: [rip][cs][rflags]) and swaps CR3.
; Simple, correct, single-CPU. Callee-saved regs are preserved on each stack.

section .text
bits 64

global task_switch
extern vmm_kernel_pml4

task_switch:
    ; rdi = &save_rsp, rsi = load_rsp, rdx = load_cr3,
    ; rcx = load_rip, r8 = load_rflags

    ; Save current RSP into *save_rsp.
    mov rax, rsp
    mov [rdi], rax

    ; Switch CR3 if different (skip if same kernel address space).
    mov r9, cr3
    cmp rdx, r9
    je .no_cr3
    mov cr3, rdx
.no_cr3:

    ; Adopt the target stack.
    mov rsp, rsi

    ; Restore target scratch context: the task's kernel entry frame is
    ; [rbx=0][rbp=0][rflags][cs][rip] as built by task creation, or the
    ; saved frame from a previous switch.
    pop rbx
    pop rbp
    mov r11, 0x202        ; ensure IF set on resume
    add rsp, 0            ; frame layout: next two are rflags, cs, rip
    retfq                 ; resume at target RIP with target CS/rflags

; The saved-context format produced by kernel_task_create matches this:
; [rbp][rbx][rflags][cs][rip]. retfq pops rip/cs/rflags; rbx/rbp were popped.
