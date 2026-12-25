// Statistics: the data lists L1..L6, one-variable statistics, regressions, histogram bins.
// All of it in double precision, and without anything of the screen: tools/test_stat.c runs it
// on a computer.
#pragma once
#include <stdbool.h>
#include "eqn.h"

#define LISTS 6
#define ROWS 200

/* The lists are columns of one table, so that a row is one observation. A value may be missing
   (NAN), in a file written elsewhere; what uses that row skips it. */
extern double lists[LISTS][ROWS];
extern int list_len[LISTS];

/* The valid rows of list lx, with ly and the frequencies lf (-1: none; then sy = 0, sw = 1), in
   sx, sy, sw. Returns how many; -1: a frequency is negative. *skipped (may be NULL): the rows
   left out because something in them is missing. */
extern double sx[ROWS], sy[ROWS], sw[ROWS];
int stat_collect(int lx, int ly, int lf, int *skipped);

/* Sorts the rows by a list; the lists as long as it move along, the others stay */
void stat_sort(int list, bool descending);

typedef struct {
	double n, mean, sum, sum2;
	double s, sigma;                /* with n - 1 and n */
	double min, q1, med, q3, max;   /* quartiles: medians of the halves, without the middle value */
	double lo, hi;                  /* the last values within 1.5 (q3 - q1) of the quartiles */
} onevar_t;

/* NULL, or what is wrong. Leaves the values in sx, sorted, with their frequencies in sw. With
   frequencies that aren't whole numbers the quartiles are NAN. */
const char *stat_onevar(onevar_t *o, int lx, int lf, int *points);

typedef enum {
	REG_LINEAR, REG_QUADRATIC, REG_CUBIC, REG_QUARTIC, REG_LOG, REG_EXP, REG_POWER, REG_SINE,
	REG_LOGISTIC, REGS
} reg_model_t;

extern const char *const reg_names[REGS];
extern const char *const reg_formulas[REGS];

typedef struct {
	reg_model_t model;
	const char *err;        /* NULL, or why there is no fit; then only n and skipped are set */
	int n, skipped;
	int ncoef;
	double c[5];            /* a, b, c, d, e of the formula; infinite if out of range */
	char ctext[5][20];
	double r, r2;           /* NAN: undefined. r only for models that are straight lines, for
	                           log, exp and power after taking logarithms */
	char text[TEXT_MAX + 1];/* as an equation */

	double x0, scale, y0, yscale, q[5];     /* the same fit around x0, see reg_value */
} reg_t;

void stat_regress(reg_t *g, reg_model_t model, int lx, int ly, int lf);
double reg_value(const reg_t *g, double x);

/* Histogram bins [start + k width, start + (k + 1) width) */
#define BINS_MAX 60
typedef struct {
	double start, width;
	int n;
	double count[BINS_MAX], most;
} bins_t;

/* start, width: as wanted, width 0 for automatic ones. false: nothing to show, or too many bins */
bool stat_bins(bins_t *b, int lx, int lf, double start, double width);
