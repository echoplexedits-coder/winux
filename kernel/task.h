/* WINUX 11 — task interface */

#ifndef WINUX_TASK_H
#define WINUX_TASK_H

#include <stdint.h>

void tasking_init(void);
int  kernel_task_create(const char *name, void (*entry)(void));
void task_exit_shim(void);
void schedule(void);
void task_yield(void);
int  task_count(void);
int  task_current_pid(void);
void task_exit_current(int code);
int  proc_reap(int *exit_code);

#endif /* WINUX_TASK_H */
