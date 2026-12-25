// Expressions, compiled once to a small stack program and evaluated per pixel column.
//
// Besides x (or t) an expression can use y, the parameters a b c d k n (the sliders), the other
// equations Y1..Y6 and their derivatives (Y1', Y2''(2x)), lists {1,2,3} that make a family of
// curves, and conditions: x^2|0<x<3 is undefined where the condition is false.
#pragma once
#include <stdint.h>
#include "ff.h"

#define EXPR_MAX_CODE 96
#define EXPR_MAX_STACK 32
#define EXPR_PARAMS 6
#define EXPR_REFS 6
#define EXPR_MAX_MEMBERS 8
/* Derivatives taken by ' through all references: Y2=Y1'', Y3=Y2'' makes 4 */
#define EXPR_MAX_PRIMES 4

typedef struct {
	uint8_t op;
	uint8_t fn;
	ff val;
} expr_insn_t;

typedef struct {
	expr_insn_t code[EXPR_MAX_CODE];
	double dval[EXPR_MAX_CODE];     // the constants again, in double precision
	int n;
	uint8_t uses;                   // EXPR_X | EXPR_Y | EXPR_PARAM
	uint8_t params;                 // bit i: parameter i
	uint8_t refs;                   // bit i: equation i
	uint8_t primes[EXPR_REFS];      // the highest derivative of it
	uint8_t members;                // length of the longest list, at least 1
} expr_t;

enum { EXPR_X = 1, EXPR_Y = 2, EXPR_T = 4, EXPR_PARAM = 8 };

/* What an expression refers to: set before evaluating */
extern const char expr_param_names[EXPR_PARAMS + 1];
extern double expr_param[EXPR_PARAMS];
void expr_set_param(int i, double v);
extern const expr_t *expr_refs[EXPR_REFS];      // NULL: undefined
extern int expr_member;                         // which element of the lists
void expr_set_y(double y);
extern ff expr_y;                               // y in single precision only

// Compiles src (e.g. "2sin(x)+x^2/3"), a function of x. Returns 0, or -1 with *err set to a
// message and *errpos to the offset in src where the problem is.
int expr_compile(expr_t *e, const char *src, const char **err, int *errpos);

// Compiles one expression from *src up to the first character that can't belong to it, where *src
// is left (or at the error, returning -1). vars: the variables allowed (EXPR_X, EXPR_Y; EXPR_T:
// t instead of x). where: conditions may follow. append: after the code already in e, which
// leaves its value on the stack.
int expr_scan(expr_t *e, const char **src, unsigned vars, int where, int append, const char **err);
// After scanning two expressions into e: their difference
void expr_subtract(expr_t *e);

ff expr_eval(const expr_t *e, ff x);

// The value in double precision and, for order 1 or 2, the exact first and second derivatives:
// out[0..order]. Slow (software doubles): for reading values off a graph, not for drawing it.
void expr_eval_jet(const expr_t *e, double x, int order, double out[3]);

// If the expression has no variables: 1, with its value in *v.
int expr_const(const expr_t *e, double *v);
