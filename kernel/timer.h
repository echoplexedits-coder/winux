/* WINUX 11 — timer interface */

#ifndef WINUX_TIMER_H
#define WINUX_TIMER_H

#include <stdint.h>

void     timer_init(void);
void     timer_tick(void);
uint64_t timer_millis(void);
void     timer_sleep_ms(uint64_t ms);

#endif /* WINUX_TIMER_H */
