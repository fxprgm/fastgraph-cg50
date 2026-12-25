// Statistics plots: P1 to P3, drawn with the curves (plot.c) and traced (graph.c).
#pragma once
#include "app.h"

#define NPLOTS 3

typedef enum { P_SCATTER, P_LINE, P_HISTOGRAM, P_BOX, P_BOX_OUTLIERS, P_TYPES } splot_type_t;
extern const char *const splot_names[P_TYPES];

typedef struct {
	bool on;
	splot_type_t type;
	int lx, ly;             /* lists, 0 to LISTS - 1 */
	int lf;                 /* the frequencies of a histogram or box plot; -1: each value counts once */
	int color;
	double start, width;    /* the histogram's bins; width 0: automatic */
} splot_t;

extern splot_t splots[NPLOTS];

/* Two lists, x and y; the other types have one, with frequencies */
bool splot_xy(const splot_t *p);
/* Whether it's on and there are data for it */
bool splot_shown(const splot_t *p);
bool splots_any(void);
/* Whether only box plots are shown, without curves: then y means nothing */
bool splots_no_y(void);
/* "P1 L1,L2" */
void splot_label(char *buf, int i);

/* Histograms, to be drawn below the curves, or all the others, above them */
void splots_draw(const view_t *v, bool histograms);

/* The window that shows all the data, with room for a legend of so many lines above them; false if
   there are none */
bool splots_fit(view_t *v, int legend);

/* What trace stops at: the points, the bars, or the five values of a box plot and its outliers */
int splot_stops(const splot_t *p);
typedef struct {
	double x, y;
	int py;                 /* the pixel row, for a box plot, which has no y; else -1 */
	char left[24], right[60];
} stop_t;
void splot_stop(int i, int k, stop_t *s);
