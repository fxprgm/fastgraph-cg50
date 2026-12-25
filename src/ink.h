// Smooth lines: coverage is collected in a mask, then blended into VRAM in one colour.
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Coordinates are in 1/32 of a pixel; the centre of pixel p is at p * INK */
#define INK 32

/* Mixes a/32 of colour c into pixel d (RGB565): the fields are spread out, so that one product
   does all three */
#define INK_FIELDS 0x07e0f81fu
#define INK_ROUND  0x02008010u

static inline uint32_t ink_spread(uint16_t c)
{
	return (c | (uint32_t)c << 16) & INK_FIELDS;
}

static inline uint16_t ink_pack(uint32_t s)
{
	s = (s + INK_ROUND) >> 5 & INK_FIELDS;
	return s | s >> 16;
}

static inline uint16_t ink_mix(uint16_t d, uint16_t c, int a)
{
	return ink_pack(ink_spread(d) * (32 - a) + ink_spread(c) * a);
}

/* A line `width` pixels thick with round ends. The ends may be a little outside the plot: |x| and
   |y| below 32000. dashed: with gaps. */
void ink_line(int x1, int y1, int x2, int y2, int width, bool dashed);

/* A disc; the diameter is in 1/32 of a pixel too, up to 7 pixels */
void ink_disc(int x, int y, int diameter);

/* The graph of a function: y[i] at pixel column i, joined[i]: with column i-1 */
#define INK_NONE (-0x40000000)          /* nothing in this column */
void ink_curve(const int *y, const bool *joined, int n, int width);

/* Blends what was drawn since the last call into VRAM, where lines that cross count once */
void ink_flush(uint16_t color);
