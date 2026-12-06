; WINUX 11 — syscall entry (Phase 4)
; User -> kernel transition via the SYSCALL instruction.
; Hardware on entry: rcx = return RIP, r11 = return RFLAGS,
; rax = syscall number, rdi/rsi/rdx = args.
;
; Frame layout (top-down): [rbp][stash][rcx(rip)][r11(flags)][rbx][rdi][rsi]
;                          [rdx][r8][r9][r10][r12][r13][r14][r15]
; Pops mirror it exactly. The stash slot holds the syscall return value so
; user registers restore cleanly while rax carries the result to SYSRET.

section .text
bits 64

global syscall_entry
extern syscall_dispatch

syscall_entry:
    push rbp
    mov rbp, rsp
    push 0             ; stash slot (return value)
    push rcx           ; return RIP
    push r11           ; return RFLAGS
    push rbx
    push rdi
    push rsi
    push rdx
    push r8
    push r9
    push r10
    push r12
    push r13
    push r14
    push r15

    ; SysV: dispatch(nr, a1, a2, a3) -> rdi, rsi, rdx, rcx
    mov rcx, rdx       ; a3
    mov rdx, rsi       ; a2
    mov rsi, rdi       ; a1
    mov rdi, rax       ; nr
    call syscall_dispatch

    mov [rbp - 8], rax ; stash result in the dedicated slot

    pop r15
    pop r14
    pop r13
    pop r12
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rsi
    pop rdi
    pop rbx
    pop r11            ; SYSRET rflags
    pop rcx            ; SYSRET rip
    pop rax            ; return value from stash
    pop rbp

    sysretq
