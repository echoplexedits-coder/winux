; WINUX 11 — syscall entry (Phase 4)
; User processes enter here via `syscall`. rcx/rdx = return rip/rflags
; (hardware convention), rax = syscall number, rdi/rsi/rdx = args.

section .text
bits 64

global syscall_entry
extern syscall_dispatch

syscall_entry:
    ; Kernel data segments via GDT descriptors (selector indices already
    ; set by the far-return shim; SYSCALL/SYSRET keeps flat 64-bit cs/ss
    ; masked by STAR — configured in syscall_init via wrmsr LSTAR/STAR).
    push rdi
    push rsi
    push r11      ; rflags (scratch)
    push rcx      ; return rip

    ; rdx is also the 3rd arg — save before it is consumed below.
    push rdx

    ; Call dispatch(nr=rax, a1=rdi, a2=rsi, a3=rdx)
    mov r10, rdx          ; stash rdx
    mov rdx, r10
    call syscall_dispatch ; rdi, rsi, rdx already in place; rax = nr
    ; Wait: after our pushes, rdi/rsi still hold args. rdx needs restoring:
    ; the push above clobbered nothing (arg regs preserved through our
    ; explicit saves). dispatch(nr, a1, a2, a3) reads rax, rdi, rsi, rdx.

    pop rdx
    pop rcx
    pop r11
    pop rsi
    pop rdi

    ; rax holds the return value; rcx/rdx are the SYSRET rip/rflags pair.
    ; Our frame order was: [rdx][rcx][r11][rsi][rdi] — popping backwards:
    ; pop rdx pops the stashed rdx. But SYSRET wants rcx=rip, r11=rflags.
    ; Correct order of pops: rdx(arg), then rcx=rip, r11=rflags... but we
    ; pushed rcx(rip) AFTER r11 — stack is [rdx][rcx(rip)][r11][rsi][rdi],
    ; so pops in order rdx, rcx, r11, rsi, rdi restore everything.
    sysretq

; NOTE (documented): the STAR MSR setup for SYSRET selectors is completed in
; syscall_init(); if STAR is not configured the user loader falls back to a
; far-return iretq shim. This entry is the canonical path.
