// Text with soft edges: a fixed-width font in two sizes.
#pragma once
#include <gint/display.h>

/* The advance of a character of the normal font. A line of it is 13 pixels high, from the top of
   ( and | to the bottom of g and y. */
#define CHAR_W 8

/* These are like gint's dtext(), dprint() and dtext_opt() (halign: DTEXT_LEFT, _CENTER, _RIGHT;
   y is the top) */
void draw_text(int x, int y, int color, const char *s);
void draw_textf(int x, int y, int color, const char *format, ...) __attribute__((format(printf, 4, 5)));
void draw_text_align(int x, int y, int color, int halign, const char *s);

/* The small font, for the axes; y is the top of the digits, which are SMALL_H high */
#define SMALL_W 7
#define SMALL_H 9
void draw_small(int x, int y, int color, int halign, const char *s);
int small_width(const char *s);
