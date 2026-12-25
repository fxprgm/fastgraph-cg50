// The equations Y1..Y6. What kind of curve one is follows from how it is written:
//   x^2-3          y=x^2-3        a function of x; may end in conditions: |0<x<3
//   r=2cos(3t)                    polar; r and xy may end in the range of t: |0<t<6pi
//   xy=cos(t),sin(t)              parametric (also without xy=)
//   x^2+y^2=9      y<sin(x)       a relation between x and y
//   y'=x-y|0,1                    a slope field; with the solution through (0, 1)
#pragma once
#include <stdbool.h>
#include "expr.h"

#define NEQ EXPR_REFS
#define TEXT_MAX 120

typedef enum { K_FUNCTION, K_POLAR, K_PARAMETRIC, K_RELATION, K_SLOPES } kind_t;
typedef enum { R_EQUAL, R_LESS, R_LESS_EQUAL, R_GREATER, R_GREATER_EQUAL } relation_t;

typedef struct {
	char text[TEXT_MAX + 1];
	int color;      /* index into palette[] */
	int width;      /* line thickness in pixels, 1..WIDTH_MAX */
	bool on;
	bool ok;        /* compiled without error */
	const char *err;
	int errpos;

	kind_t kind;
	expr_t code;    /* f(x), r(t), x(t), left - right side, or y'(x, y) */
	expr_t code2;   /* y(t) */
	relation_t rel;
	bool has_lo;    /* lo, hi given: the range of t, or the solution's point */
	expr_t lo, hi;
	int members;    /* curves in the family */
	unsigned params;/* parameters used, also by the equations it refers to */
} equation_t;

extern equation_t eqs[NEQ];

/* Compiles eqs[i].text on its own: for the editor */
bool eq_parse(equation_t *e);
/* Compiles all, with the references between them. To be called after any change. */
void eqs_compile(void);
/* The range of t (0 to 2pi unless given), or the solution's point; false if undefined or empty */
bool eq_range(const equation_t *e, double *lo, double *hi);
bool eq_start(const equation_t *e, double *x, double *y);

/* The point of a parametric or polar curve at t, with derivatives with respect to t for order 1.
   Of a function: (t, f(t)). The family member is expr_member. */
void eq_point(const equation_t *e, double t, int order, double x[3], double y[3]);
/* In single precision; false where undefined */
bool eq_point_ff(const equation_t *e, ff t, ff *x, ff *y);
