/*
 * ft800_extra.h
 * Instrucciones del FT800 que no tienen función en FT800_TIVA. Se mandan con EscribeRam32().
 */

#ifndef FT800_EXTRA_H_
#define FT800_EXTRA_H_

#include <stdint.h>

#define DL_BEGIN(p) ((31UL << 24) | (p))
#define DL_END() (33UL << 24)
#define DL_VERTEX2F(x, y) ((1UL << 30) | (((uint32_t)(x) & 32767UL) << 15) | ((uint32_t)(y) & 32767UL))
#define DL_POINT_SIZE(s) ((13UL << 24) | ((uint32_t)(s) & 8191UL))
#define DL_LINE_WIDTH(w) ((14UL << 24) | ((uint32_t)(w) & 4095UL))
#define DL_COLOR_RGB(c) ((4UL << 24) | ((uint32_t)(c) & 0xFFFFFFUL))
#define DL_COLOR_A(a) ((16UL << 24) | ((uint32_t)(a) & 255UL))
#define DL_SCISSOR_XY(x, y) ((27UL << 24) | (((uint32_t)(x) & 511UL) << 9) | ((uint32_t)(y) & 511UL))
#define DL_SCISSOR_SIZE(w, h) ((28UL << 24) | (((uint32_t)(w) & 1023UL) << 10) | ((uint32_t)(h) & 1023UL))
#define DL_BITMAP_HANDLE(h) ((5UL << 24) | ((uint32_t)(h) & 31UL))
#define DL_BITMAP_SOURCE(a) ((1UL << 24) | ((uint32_t)(a) & 1048575UL))
#define DL_BITMAP_LAYOUT(f, s, h) ((7UL << 24) | (((uint32_t)(f) & 31UL) << 19) | (((uint32_t)(s) & 1023UL) << 9) | ((uint32_t)(h) & 511UL))
#define DL_BITMAP_SIZE(fi, wx, wy, w, h) ((8UL << 24) | (((uint32_t)(fi) & 1UL) << 20) | (((uint32_t)(wx) & 1UL) << 19) | \
        (((uint32_t)(wy) & 1UL) << 18) | (((uint32_t)(w) & 511UL) << 9) | ((uint32_t)(h) & 511UL))

#define PRIM_BITMAPS 1
#define PRIM_POINTS 2
#define PRIM_LINES 3
#define PRIM_RECTS 9

#define FMT_L4 2

#endif
