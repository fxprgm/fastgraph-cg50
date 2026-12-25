// Text with soft edges: see text.h.

#include "text.h"
#include "app.h"
#include "ink.h"
#include "font.inc"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The background is seldom more than one colour, so the 14 mixtures with it are kept */
static uint16_t mixed[16];
static int fore = -1, back = -1;

static void mix_with(uint16_t bg, uint16_t color)
{
	uint32_t b = ink_spread(bg), c = ink_spread(color);
	for (int a = 0; a < 16; a++) {
		int k = (a * 32 + 7) / 15;
		mixed[a] = ink_pack(b * (32 - k) + c * k);
	}
	back = bg;
	fore = color;
}

/* A character with the cell's top left corner at (x, y) */
static void glyph(int x, int y, uint16_t color, const uint32_t *rows, int n, int w)
{
	if (x <= -w || x >= SCREEN_W)
		return;
	bool cut = x < 0 || x + w > SCREEN_W;
	for (int j = 0; j < n; j++) {
		uint32_t row = rows[j];
		if (!row || y + j < 0 || y + j >= SCREEN_H)
			continue;
		uint16_t *p = gint_vram + (y + j) * SCREEN_W + x;
		for (int i = x; row; row <<= 4, p++, i++) {
			int a = row >> 28;
			if (!a || (cut && (i < 0 || i >= SCREEN_W)))
				continue;
			if (*p == back)
				*p = mixed[a];
			else if (a == 15)
				*p = color;
			else {
				int k = (a * 32 + 7) / 15;
				*p = ink_mix(*p, color, k);
			}
		}
	}
}

/* What is under the first character is most likely the background */
static void start(int x, int y, int color)
{
	x = x < 0 ? 0 : x >= SCREEN_W ? SCREEN_W - 1 : x;
	y = y < 0 ? 0 : y >= SCREEN_H ? SCREEN_H - 1 : y;
	uint16_t bg = gint_vram[y * SCREEN_W + x];
	if (bg != back || color != fore)
		mix_with(bg, color);
}

static int left(int x, int halign, int width)
{
	return halign == DTEXT_CENTER ? x - (width >> 1) : halign == DTEXT_RIGHT ? x - width + 1 : x;
}

void draw_text(int x, int y, int color, const char *s)
{
	enum { ROWS = sizeof text_glyphs[0] / 4, BASE = 11 };
	start(x, y, color);
	for (; *s; s++, x += CHAR_W)
		if (*s > ' ' && *s <= '~')
			glyph(x, y + BASE - TEXT_UP, color, text_glyphs[*s - ' '], ROWS, CHAR_W);
}

void draw_textf(int x, int y, int color, const char *format, ...)
{
	char b[128];
	va_list args;
	va_start(args, format);
	vsnprintf(b, sizeof b, format, args);
	va_end(args);
	draw_text(x, y, color, b);
}

void draw_text_align(int x, int y, int color, int halign, const char *s)
{
	draw_text(left(x, halign, strlen(s) * CHAR_W), y, color, s);
}

/* In the small font numbers are set closer around the signs in them; the digits stay SMALL_W wide */
static int closer(char c)
{
	return c == '.' ? 2 : c == '-' || c == '/' ? 1 : 0;
}

int small_width(const char *s)
{
	int w = 0;
	for (; *s; s++)
		w += SMALL_W - closer(*s);
	return w;
}

void draw_small(int x, int y, int color, int halign, const char *s)
{
	enum { ROWS = sizeof small_glyphs[0] / 4 };
	x = left(x, halign, small_width(s));
	start(x, y, color);
	for (; *s; x += SMALL_W - closer(*s), s++)
		if (*s > ' ' && *s <= '~')
			glyph(x - (closer(*s) && *s != '/'), y + SMALL_H - SMALL_UP, color, small_glyphs[*s - ' '], ROWS, SMALL_W);
}
