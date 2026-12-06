/* WINUX 11 — console interface */

#ifndef WINUX_CONSOLE_H
#define WINUX_CONSOLE_H

#include <stdint.h>
#include <stddef.h>

struct limine_framebuffer;

void console_init(struct limine_framebuffer *fb);
void console_putchar(char c);
void console_puts(const char *s);
void console_clear(void);

#endif /* WINUX_CONSOLE_H */
