#ifndef GBA_SCALE_H
#define GBA_SCALE_H

#include <stdint.h>

/* extra effects laid over the hard 320-column picture (GBA menu "滤镜效果") */
#define GBA_FX_NONE      0
#define GBA_FX_SCANLINE  1   /* every other output row dimmed: horizontal scanlines */
#define GBA_FX_DOTMATRIX 2   /* grid of dimmed rows/columns: LCD dot matrix */
#ifndef GBA_FX_DOT_PERIOD
#define GBA_FX_DOT_PERIOD 2  /* one dimmed row and column every N output pixels */
#endif

/* brightness of a dimmed scanline / grid line, out of 32 (24 = 75%) */
#ifndef GBA_FX_DIM_W
#define GBA_FX_DIM_W 27
#endif

/* 565 pixel scaled to GBA_FX_DIM_W/32 of its brightness, per channel, so
 * R/G/B stay in their own fields (no carry between channels) */
static inline uint16_t gba_dim565(uint16_t c)
{
    uint32_t r = c & 0x1Fu, g = (c >> 5) & 0x3Fu, b = (c >> 11) & 0x1Fu;
    r = (r * GBA_FX_DIM_W) >> 5;
    g = (g * GBA_FX_DIM_W) >> 5;
    b = (b * GBA_FX_DIM_W) >> 5;
    return (uint16_t)(r | (g << 5) | (b << 11));
}

/* the scaler's row ring (AHB, 3.2 KB): 1, or 0 when there is no room (the
 * caller then keeps its nearest-neighbour scaler) */
int gba_scale_init(void);
/* the 240x160 picture to 320 x out_h rows at dst (the LCD buffer, the first
 * of the rows to write): the arcade core's 3:4 lane and DMA2D row blend
 * (gba_scale.c), with an optional GBA_FX_* effect on top */
void gba_scale_320_fx(const uint16_t *src, uint16_t *dst, int out_h, int fx);
void gba_scale_320(const uint16_t *src, uint16_t *dst, int out_h);

#endif
