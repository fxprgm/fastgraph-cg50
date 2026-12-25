// Drawing the plot into VRAM: grid, axes, all kinds of curves, legend.
#pragma once
#include "app.h"

typedef struct {
	uint32_t plot_us;   /* grid, axes and curves into VRAM */
	uint32_t lcd_us;    /* VRAM to the display */
	uint32_t grid_us;   /* background, grid, axes and labels */
	uint32_t eq_us[NEQ];/* each curve */
	uint32_t stat_us;   /* the statistics plots */
	int points;         /* expression evaluations */
} timing_t;

extern bool show_grid, show_legend;

/* Everything above the F-key labels, plot_w wide; fills in all of t but lcd_us. Relations are
   drawn on a coarse grid of cells first, which is fast; fine: on a finer one. */
void plot_render(const view_t *v, timing_t *t, bool fine);
/* How many lines the legend has; 0 if it's off */
int legend_lines(void);
/* Whether a relation is shown, so that a fine drawing would differ */
bool plot_has_relations(void);

/* For what is drawn on top: */
int px_of(const view_t *v, double x);
int py_of(const view_t *v, double y);
void clip_rect(int x1, int y1, int x2, int y2, int color);
void dotted_column(int x, uint16_t color);
int ink_x(const view_t *v, double x);
int ink_y(const view_t *v, double y);
/* A line between two points, `width` pixels thick; ink_flush() draws it (ink.h) */
void plot_segment(const view_t *v, double x1, double y1, double x2, double y2, int width);
/* Tints the area between function f and function g, or the x axis if g is NULL */
void plot_fill(const view_t *v, const equation_t *f, int fm, const equation_t *g, int gm,
	double from, double to);
/* The solution of slope field e through a point */
void plot_solution(const view_t *v, const equation_t *e, double x, double y, int width);
/* x of each pixel column's centre in the last plot */
extern ff plot_xs[PLOT_W];
