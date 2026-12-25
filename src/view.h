// The window: the part of the plane on the screen, and the zooms.
#pragma once
#include <stdbool.h>

#define SCREEN_W 396
#define SCREEN_H 224

/* The plot's size in pixels. plot_w is its width now: less than PLOT_W beside the table. */
#define PLOT_W 396
#define PLOT_H 206
extern int plot_w;

typedef struct {
	double xmin, xmax, ymin, ymax;
	bool pi;        /* x axis labelled in multiples of pi */
} view_t;

/* x from -10 to 10 with square pixels */
void view_standard(view_t *v);
/* x from -2pi to 2pi with square pixels, labelled in multiples of pi */
void view_trig(view_t *v);
/* The y scale made equal to the x scale, around the same centre */
void view_square(view_t *v);
/* The finer of the two scales made equal to the other: everything stays in the window */
void view_square_out(view_t *v);

/* Scale the window by fx and fy around the point (x, y), which stays where it is */
void view_scale(view_t *v, double x, double y, double fx, double fy);
/* Move it by fractions of its size */
void view_pan(view_t *v, double fx, double fy);

/* Whether it can be drawn: the curves are single-precision, so a window can't be too small for
   how far it is from 0 (neighbouring pixels would get the same x), nor absurdly large. */
bool view_valid(const view_t *v);

/* The step of the trace cursor: a round number, at least one pixel */
double view_trace_step(const view_t *v);

/* The spacing of x ticks: m x 10^e, or with pi labels m/den x pi (*den != 0) */
double view_xtick(const view_t *v, int *m, int *e, int *den);

/* y range for n values (sorted in place), showing all of them unless a few are far out (poles) */
bool view_fit_y(view_t *v, float *ys, int n);
