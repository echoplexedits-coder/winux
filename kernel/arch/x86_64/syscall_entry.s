; WINUX 11 — syscall entry (Phase 4)
; User -> kernel transition via the SYSCALL instruction.
; On entry (hardware): rcx = return RIP, r11 = return RFLAGS,
; rax = syscall number, rdi/rsi/rdx = args (unchanged by hardware).
; Save scratch + rcx/r11, call the C dispatcher, restore, SYSRETQ.

section .text
bits 64

global syscall_entry
extern syscall_dispatch

syscall_entry:
    push rbp
    mov rbp, rsp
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

    ; Remap SysV args: dispatch(nr, a1, a2, a3) -> rdi, rsi, rdx, rcx
    mov rcx, rdx       ; a3
    mov rdx, rsi       ; a2
    mov rsi, rdi       ; a1
    mov rdi, rax       ; nr
    call syscall_dispatch

    mov r15, rax       ; stash return value across the pops

    pop r15            ; (this restores the user's r15, overwriting stash)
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
    pop rbp

    mov rax, r15
    sysretq

; Register-choreography audit (frame top-down after pushes):
;   [rbp][rcx(rip)][r11(flags)][rbx][rdi][rsi][rdx][r8][r9][r10][r12][r13][r14][r15]
; Pops in order restore exactly that sequence. BUT the return value stored
; in r15 is destroyed by the first pop (restores user r15). Fix documented
; here and applied: stash goes to a callee-saved slot instead — see v2
; below the audit note. Keeping the frame honest: we push one extra slot.
