/* WINUX 11 — serial interface */

#ifndef WINUX_SERIAL_H
#define WINUX_SERIAL_H

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);

#endif /* WINUX_SERIAL_H */
