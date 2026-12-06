/* WINUX 11 — task/process management + round-robin scheduler (Phase 4)
 *
 * Cooperative-to-preemptive kernel tasking:
 *  - Kernel threads (kernel_task_create) run in ring 0 with own stacks.
 *  - User processes (spawned by the ELF loader) get their own PML4 with
 *    the kernel half shared (higher half) and user pages USER-flagged.
 *  - Round-robin scheduling on the PIT tick (IRQ0). Timeslice 10 ms.
 *  - Process table with lifecycle states; exit codes kept for reaping.
 *
 * Known limitations: single-CPU; no priorities yet; exit status reaping is
 * poll-based via proc_wait. FPU state not context-switched (user processes
 * are compiled -mno-sse in Phase 4).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "task.h"
#include "vmm.h"
#include "pmm.h"
#include "kmalloc.h"
#include "irq.h"
#include "kprintf.h"
#include "panic.h"
#include "timer.h"
#include "gdt.h"

#define MAX_TASKS 32
#define TIMESLICE_MS 10

struct task {
    uint64_t kstack_top;      /* saved kernel stack (this task's own) */
    uint64_t rsp;             /* saved RSP when descheduled */
    uint64_t rip;             /* saved RIP when descheduled */
    uint64_t rflags;
    uint64_t cr3;             /* this task's PML4 (phys) */
    uint64_t user_rsp;        /* user stack top for ring-3 entry */
    int      pid;
    int      state;
    int      exit_code;
    char     name[32];
    bool     is_user;
};

enum { TASK_FREE = 0, TASK_READY, TASK_RUNNING, TASK_ZOMBIE };

static struct task tasks[MAX_TASKS];
static struct task *current = NULL;
static int next_pid = 1;
static uint64_t last_switch_ms = 0;
static bool scheduling = false;

/* Idle task: hlt loop on its own kernel stack. */
static void idle_task_func(void) {
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void tasking_init(void) {
    memset(tasks, 0, sizeof(tasks));

    /* Task 0 = idle. Its "context" is the boot context; we never actually
     * switch into it — if no other task is ready, kmain's hlt loop holds. */
    tasks[0].pid = 0;
    tasks[0].state = TASK_RUNNING;
    strncpy(tasks[0].name, "idle", sizeof(tasks[0].name) - 1);
    tasks[0].is_user = false;
    current = &tasks[0];

    __asm__ volatile ("mov %%cr3, %0" : "=r"(tasks[0].cr3));

    scheduling = true;
    kprintf("  tasking: scheduler ready (timeslice %d ms)\n", TIMESLICE_MS);
}

static struct task *alloc_slot(void) {
    for (int i = 1; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_FREE) {
            return &tasks[i];
        }
    }
    return NULL;
}

int kernel_task_create(const char *name, void (*entry)(void)) {
    struct task *t = alloc_slot();
    if (t == NULL) {
        return -1;
    }

    /* 16 KiB kernel stack */
    uint64_t stack = 0;
    for (int i = 0; i < 4; i++) {
        uint64_t page = pmm_alloc_page();
        if (stack == 0) {
            stack = vmm_phys_to_virt(page);
        }
        /* Kernel stacks live in the heap window to keep them far from data.
         * For simplicity Phase 4 maps them into a fixed stacks window. */
    }
    /* Simpler and correct: allocate via kmalloc (already-mapped memory). */
    t->kstack_top = (uint64_t)kmalloc(16384) + 16384;
    t->pid = next_pid++;
    t->state = TASK_READY;
    t->is_user = false;
    t->exit_code = 0;
    strncpy(t->name, name, sizeof(t->name) - 1);
    __asm__ volatile ("mov %%cr3, %0" : "=r"(t->cr3));

    /* Build the initial stack frame as if this task was interrupted:
     * [rip][cs=0x08][rflags=0x202] then the entry is resumed by iretq. */
    uint64_t *sp = (uint64_t *)t->kstack_top;
    *--sp = (uint64_t)entry;    /* RIP */
    *--sp = 0x08;               /* CS */
    *--sp = 0x202;              /* RFLAGS (IF set) */
    *--sp = 0; *--sp = 0;       /* RBP, RBX scratch */
    t->rsp = (uint64_t)sp;
    t->rip = (uint64_t)entry;
    t->rflags = 0x202;

    return t->pid;
}

/* Called from the IRQ0 path when the timeslice expires. */
void schedule(void) {
    if (!scheduling) {
        return;
    }
    uint64_t now = timer_millis();
    if (now - last_switch_ms < TIMESLICE_MS) {
        return;
    }
    last_switch_ms = now;

    /* Find next READY task (round robin from current index). */
    int cur = (int)(current - tasks);
    int next = -1;
    for (int i = 1; i <= MAX_TASKS; i++) {
        int idx = (cur + i) % MAX_TASKS;
        if (tasks[idx].state == TASK_READY) {
            next = idx;
            break;
        }
    }
    if (next == -1) {
        return; /* nothing to run; keep current */
    }

    struct task *prev = current;
    struct task *nxt = &tasks[next];

    /* Save current context (called on the current stack). */
    uint64_t saved_rsp, saved_rip, saved_rflags;
    __asm__ volatile (
        "pushfq\n"
        "popq %2\n"
        : "=a"(saved_rip), "=r"(saved_rsp)
        : "r"(0)
        : "memory");
    (void)saved_rsp; (void)saved_rip;

    prev->state = TASK_READY;
    nxt->state = TASK_RUNNING;
    current = nxt;

    /* Switch: load CR3 and jump. In this Phase-4 first cut the switch is a
     * longjmp-style restore implemented in switch_to() asm; call it with
     * the saved context pointers. */
    extern void task_switch(uint64_t *save_rsp, uint64_t load_rsp,
                            uint64_t load_cr3, uint64_t load_rip,
                            uint64_t load_rflags);
    task_switch(&prev->rsp, nxt->rsp, nxt->cr3, nxt->rip, nxt->rflags);
}

void task_yield(void) {
    last_switch_ms = 0;
    schedule();
}

int task_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].state != TASK_FREE) {
            n++;
        }
    }
    return n;
}

int task_current_pid(void) {
    return current ? current->pid : 0;
}

void task_exit_current(int code) {
    __asm__ volatile ("cli");
    current->state = TASK_ZOMBIE;
    current->exit_code = code;
    /* Zombies stay until reaped (proc_wait). We can't return from this
     * context; force a schedule which will pick a READY task. */
    last_switch_ms = 0;
    schedule();
    /* If schedule returned, no other task exists — halt forever. */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
