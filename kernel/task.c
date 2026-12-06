/* WINUX 11 — task management + cooperative scheduler (Phase 4, part 1)
 *
 * Design (deliberately minimal and testable first):
 *  - Kernel tasks with private 16 KiB stacks allocated from the heap.
 *  - Cooperative switching via task_yield()/schedule(): stack-switching with
 *    return-address frames — no iretq games, no per-task register blocks.
 *    The timer IRQ calls schedule() after EOI, so tasks get preempted on the
 *    10 ms tick while remaining correct on real hardware.
 *  - Round-robin over READY tasks; zombies stay for reaping.
 *
 * Known limitations (documented): single CPU, kernel-space tasks only in
 * this commit; ring-3 user processes + ELF loading are the next commit on
 * this branch (phase-4), building on this verified switching core.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "task.h"
#include "kmalloc.h"
#include "kprintf.h"
#include "timer.h"
#include "limine.h"

#define MAX_TASKS 32
#define TIMESLICE_MS 10
#define STACK_SIZE  16384

enum { TASK_FREE = 0, TASK_READY, TASK_RUNNING, TASK_ZOMBIE };

struct task {
    uint64_t rsp;         /* saved kernel RSP (points at return address) */
    uint64_t kstack_base; /* for future teardown */
    int      pid;
    int      state;
    int      exit_code;
    char     name[32];
    volatile uint64_t runtime_ms;
};

static struct task tasks[MAX_TASKS];
static struct task *current = NULL;
static int next_pid = 1;
static uint64_t last_switch_ms = 0;
static bool scheduling = false;

extern uint64_t g_hhdm_offset;

void tasking_init(void) {
    memset(tasks, 0, sizeof(tasks));

    /* Task 0: the boot context (kmain). It is "running" until first yield. */
    tasks[0].pid = 0;
    tasks[0].state = TASK_RUNNING;
    strncpy(tasks[0].name, "boot", sizeof(tasks[0].name) - 1);
    current = &tasks[0];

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

    uint64_t stack = (uint64_t)kmalloc(STACK_SIZE);
    if (stack == 0) {
        return -1;
    }
    t->kstack_base = stack;
    t->pid = next_pid++;
    t->state = TASK_READY;
    t->exit_code = 0;
    strncpy(t->name, name, sizeof(t->name) - 1);

    /* Initial frame (top-down): [exit-shim][entry-as-return-address]
     * The first switch does "ret" into entry; if entry ever returns, the
     * return address is task_exit_shim which records the exit and halts. */
    uint64_t *sp = (uint64_t *)(stack + STACK_SIZE);
    sp--;                    /* keep 16-byte alignment of the slot below */
    *--sp = (uint64_t)task_exit_shim;
    *--sp = (uint64_t)entry;
    t->rsp = (uint64_t)sp;

    return t->pid;
}

void task_exit_shim(void) {
    /* A kernel task returned from its entry function. */
    task_exit_current(0);
}

void schedule(void) {
    if (!scheduling) {
        return;
    }
    uint64_t now = timer_millis();
    if (now - last_switch_ms < TIMESLICE_MS) {
        return;
    }
    last_switch_ms = now;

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
        return; /* keep current task */
    }

    struct task *prev = current;
    struct task *nxt = &tasks[next];

    prev->state = TASK_READY;
    nxt->state = TASK_RUNNING;
    current = nxt;

    /* Stack switch. Saves our RSP (return address on top) into prev->rsp,
     * adopts nxt->rsp, and "returns" into the next task. When this task is
     * scheduled again later, the ret in task_switch resumes us exactly
     * where we are. */
    extern void task_switch(uint64_t *save_rsp, uint64_t load_rsp);
    task_switch(&prev->rsp, nxt->rsp);
}

void task_yield(void) {
    last_switch_ms = 0;   /* force a switch on next schedule() */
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
    kprintf("  task: pid %d exited (%d)\n", current->pid, code);

    last_switch_ms = 0;
    schedule();
    /* If we come back, nothing else to run: park forever on this stack. */
    for (;;) {
        __asm__ volatile ("sti; hlt; cli");
    }
}

/* Reap the first zombie. Returns pid or -1. */
int proc_reap(int *exit_code) {
    for (int i = 1; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_ZOMBIE) {
            if (exit_code) {
                *exit_code = tasks[i].exit_code;
            }
            int pid = tasks[i].pid;
            if (tasks[i].kstack_base) {
                kfree((void *)tasks[i].kstack_base);
            }
            tasks[i].state = TASK_FREE;
            tasks[i].kstack_base = 0;
            return pid;
        }
    }
    return -1;
}
