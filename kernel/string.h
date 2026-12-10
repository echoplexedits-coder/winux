/* WINUX 11 — freestanding string interface */

#ifndef WINUX_STRING_H
#define WINUX_STRING_H

#include <stddef.h>

void  *memcpy(void *dst, const void *src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);
size_t strlen(const char *s);
int    strncmp(const char *a, const char *b, size_t n);
char  *strncpy(char *dst, const char *src, size_t n);
char  *strchr(const char *s, int c);

#endif /* WINUX_STRING_H */
