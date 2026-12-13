/* SPDX-License-Identifier: MIT */
/* Small drawing helpers a core can use for its 240 x 240 screen (RGB565, byte-swapped as the FM-1's panel takes
 * it). Header-only: include it in one file of the core. The font is Terminus 8 x 16 (SIL OFL 1.1), as Quod's
 * gen/quod_font.h has it. */
#pragma once
#include <stdint.h>
#include "fw.h"

#ifndef FW_GFX_FONT_DEFINED
#define FW_GFX_FONT_DEFINED
typedef struct {
    uint8_t h, adv, first, last;
    const uint8_t *rows;
} qfont_t;
#include "quod_font.h"
#endif

static inline uint16_t fwg_rgb(uint32_t r, uint32_t g, uint32_t b)
{
    uint16_t v = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
    return (uint16_t)(v >> 8 | v << 8);
}
static inline void fwg_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > FW_SCREEN) w = FW_SCREEN - x;
    if (y + h > FW_SCREEN) h = FW_SCREEN - y;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) fb[(y + j) * FW_SCREEN + x + i] = c;
}
static inline int fwg_text(uint16_t *fb, int x, int y, const char *s, uint16_t c)
{
    for (; *s; s++, x += 8) {
        int ch = (uint8_t)*s, r, b;
        if (ch < 32 || ch > 126) ch = '?';
        for (r = 0; r < 16; r++)
            for (b = 0; b < 8; b++)
                if (QFONT_S_ROWS[ch - 32][r] & 0x80 >> b) {
                    int px = x + b, py = y + r;
                    if ((unsigned)px < FW_SCREEN && (unsigned)py < FW_SCREEN) fb[py * FW_SCREEN + px] = c;
                }
    }
    return x;
}
