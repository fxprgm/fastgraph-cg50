// Points of interest of the curves: roots, extrema, intersections, inflections; and areas.
//
// The window is cut into one segment per pixel column. A point is found where the function (or a
// derivative, computed exactly: expr_eval_jet) changes sign across a segment, then located to
// double precision. Sign changes at poles and jumps are recognized and skipped. Samples are made
// when needed and kept until the window or the curves change.
#pragma once
#include <stdbool.h>
#include "expr.h"

/* A function and which member of its family */
typedef struct {
	const expr_t *f;
	int member;
} an_curve_t;

#define AN_CURVES (EXPR_REFS * EXPR_MAX_MEMBERS)

typedef enum {
	AN_ROOT,        /* also where the curve touches the axis, or its domain ends on it */
	AN_EXTREMUM,
	AN_INFLECTION,
	AN_CROSS,       /* intersection with the curve `other` */
} an_kind_t;

/* Starts afresh with n curves on a window. Curves whose f is NULL are ignored. */
void an_reset(const an_curve_t *curves, int n, double xmin, double xmax);

/* The first point of that kind strictly to the right (dir = 1) or left (-1) of x, not beyond
   limit, within the window */
bool an_next(int curve, an_kind_t kind, int other, double x, int dir, double limit, double *found);

/* The one nearest to x, on either side or at x itself */
bool an_nearest(int curve, an_kind_t kind, int other, double x, double *found);

/* For an extremum: whether it is a maximum */
bool an_is_max(int curve, double x);

/* Two points closer than this are the same one */
double an_eps(void);

typedef enum { AN_OK, AN_ROUGH, AN_UNDEFINED } an_area_t;

/* The integral from a to b of f, or of f - g if g isn't NULL. effort limits the time spent on
   difficult ones: 150 is thorough. */
an_area_t an_area(const an_curve_t *f, const an_curve_t *g, double a, double b, int effort, double *area);
