; WINUX 11 — syscall entry (Phase 4)
; User -> kernel transition via the SYSCALL instruction.
; On entry (hardware): rcx = return RIP, r11 = return RFLAGS,
; rax = syscall number, rdi/rsi/rdx = args (unchanged).
; We save all scratch regs, call the C dispatcher with the SysV convention,
; restore, and SYSRETQ back with rax as the return value.

section .text
bits 64

global syscall_entry
extern syscall_dispatch

syscall_entry:
    ; Save everything the C call may clobber, plus SYSRET's rcx/r11.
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

    ; syscall_dispatch(nr = rax, a1 = rdi, a2 = rsi, a3 = rdx)
    ; rdi/rsi/rdx already hold the args; move nr into rdi's shadow is NOT
    ; needed — use the 4-arg form: dispatch(rax, rdi, rsi, rdx).
    ; C wants: rdi=nr, rsi=a1, rdx=a2, rcx=a3.
    mov rcx, rdx        ; a3
    mov rdx, rsi        ; a2
    mov rsi, rdi        ; a1
    mov rdi, rax        ; nr
    call syscall_dispatch

    ; Stash return value (rax) before restoring scratch.
    mov r15, rax

    pop r15_old_unused:
    ; (placeholder removed — see pops below)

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
    pop r11
    pop rcx
    pop rbp

    mov rax, r15
    sysretq

; NOTE: the frame order must match the pops exactly. Frame (top-down after
; pushes): rbp,rcx,r11,rbx,rdi,rsi,rdx,r8,r9,r10,r12,r13,r14,r15.
; Pops: r15,r14,r13,r12,r10,r9,r8,rdx,rsi,rdi,rbx,r11,rcx,rbp — correct.
