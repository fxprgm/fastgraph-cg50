// Expressions in x, compiled once to a small stack program and evaluated per pixel column.
#pragma once
#include <stdint.h>
#include "ff.h"

#define EXPR_MAX_CODE 96
#define EXPR_MAX_STACK 32

typedef struct {
	uint8_t op;
	uint8_t fn;
	ff val;
} expr_insn_t;

typedef struct {
	expr_insn_t code[EXPR_MAX_CODE];
	double dval[EXPR_MAX_CODE];     // the constants again, in double precision
	int n;
} expr_t;

// Compiles src (e.g. "2sin(x)+x^2/3"). Returns 0, or -1 with *err set to a message and *errpos
// to the offset in src where the problem is.
int expr_compile(expr_t *e, const char *src, const char **err, int *errpos);

ff expr_eval(const expr_t *e, ff x);

// The value in double precision and, for order 1 or 2, the exact first and second derivatives:
// out[0..order]. Slow (software doubles): for reading values off a graph, not for drawing it.
void expr_eval_jet(const expr_t *e, double x, int order, double out[3]);

// If the expression has no x: 1, with its value in *v.
int expr_const(const expr_t *e, double *v);
