/* WINUX 11 — font interface */

#ifndef WINUX_FONT_H
#define WINUX_FONT_H

#include <stdint.h>

extern const uint8_t font_8x16[95][16];
const uint8_t *font_glyph(uint8_t c);

#endif /* WINUX_FONT_H */
