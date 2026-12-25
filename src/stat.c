#include "stat.h"
#include "num.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double lists[LISTS][ROWS];
int list_len[LISTS];
double sx[ROWS], sy[ROWS], sw[ROWS];

#define TWO_PI 6.28318530717958647692

int stat_collect(int lx, int ly, int lf, int *skipped)
{
	int n = 0, skip = 0, len = list_len[lx];
	if (ly >= 0 && list_len[ly] > len)
		len = list_len[ly];
	for (int i = 0; i < len; i++) {
		double x = i < list_len[lx] ? lists[lx][i] : NAN;
		double y = ly < 0 ? 0 : i < list_len[ly] ? lists[ly][i] : NAN;
		double w = lf < 0 ? 1 : i < list_len[lf] ? lists[lf][i] : NAN;
		if (w < 0)
			return -1;
		if (w == 0)
			continue;
		if (!isfinite(x) || !isfinite(y) || !isfinite(w)) {
			skip++;
			continue;
		}
		sx[n] = x;
		sy[n] = y;
		sw[n++] = w;
	}
	if (skipped)
		*skipped = skip;
	return n;
}

static const double *sort_key;
static int sort_sign;

static int compare_rows(const void *a, const void *b)
{
	int i = *(const short *)a, j = *(const short *)b;
	double x = sort_key[i], y = sort_key[j];
	/* missing values last; equal ones keep their order */
	if (isnan(x) || isnan(y))
		return isnan(x) && isnan(y) ? i - j : isnan(x) ? 1 : -1;
	return x < y ? -sort_sign : x > y ? sort_sign : i - j;
}

void stat_sort(int list, bool descending)
{
	static short order[ROWS];
	static double old[ROWS];
	int n = list_len[list];
	for (int i = 0; i < n; i++)
		order[i] = i;
	sort_key = lists[list];
	sort_sign = descending ? -1 : 1;
	qsort(order, n, sizeof *order, compare_rows);
	for (int l = 0; l < LISTS; l++) {
		if (list_len[l] != n)
			continue;
		memcpy(old, lists[l], n * sizeof *old);
		for (int i = 0; i < n; i++)
			lists[l][i] = old[order[i]];
	}
}

/* ---- One variable ---- */

/* The value number k (from 0) when each of the sorted values is repeated as often as it counts */
static double nth(int n, double k)
{
	int i = 0;
	while (i < n - 1 && k >= sw[i])
		k -= sw[i++];
	return sx[i];
}

/* The median of the values number from .. from + count - 1 */
static double median(int n, double from, double count)
{
	double h = floor((count - 1) / 2);
	double a = nth(n, from + h);
	return fmod(count, 2) == 1 ? a : (a + nth(n, from + h + 1)) / 2;
}

const char *stat_onevar(onevar_t *o, int lx, int lf, int *points)
{
	int n = stat_collect(lx, -1, lf, NULL);
	*points = 0;
	if (n < 0)
		return "A frequency is negative";
	if (!n)
		return "No data";
	/* by insertion: x and the frequencies together */
	for (int i = 1; i < n; i++) {
		double x = sx[i], w = sw[i];
		int j = i;
		for (; j > 0 && sx[j - 1] > x; j--) {
			sx[j] = sx[j - 1];
			sw[j] = sw[j - 1];
		}
		sx[j] = x;
		sw[j] = w;
	}
	*points = n;
	memset(o, 0, sizeof *o);
	bool whole = true;
	for (int i = 0; i < n; i++) {
		o->n += sw[i];
		o->sum += sw[i] * sx[i];
		o->sum2 += sw[i] * sx[i] * sx[i];
		whole &= sw[i] == floor(sw[i]);
	}
	o->mean = o->sum / o->n;
	double s2 = 0, s1 = 0;
	for (int i = 0; i < n; i++) {
		double d = sx[i] - o->mean;
		s1 += sw[i] * d;
		s2 += sw[i] * d * d;
	}
	s2 -= s1 * s1 / o->n;
	if (s2 < 0)
		s2 = 0;
	o->sigma = sqrt(s2 / o->n);
	o->s = o->n > 1 ? sqrt(s2 / (o->n - 1)) : NAN;
	o->min = sx[0];
	o->max = sx[n - 1];
	o->q1 = o->med = o->q3 = o->lo = o->hi = NAN;
	if (whole) {
		double half = floor(o->n / 2);
		o->med = median(n, 0, o->n);
		o->q1 = half ? median(n, 0, half) : o->med;
		o->q3 = half ? median(n, o->n - half, half) : o->med;
		double reach = 1.5 * (o->q3 - o->q1);
		int i = 0, j = n - 1;
		while (sx[i] < o->q1 - reach)
			i++;
		while (sx[j] > o->q3 + reach)
			j--;
		o->lo = sx[i];
		o->hi = sx[j];
	}
	return NULL;
}

/* ---- Least squares ---- */

const char *const reg_names[REGS] = {
	"Linear", "Quadratic", "Cubic", "Quartic", "Logarithmic", "Exponential", "Power", "Sine", "Logistic",
};
const char *const reg_formulas[REGS] = {
	"ax+b", "ax^2+bx+c", "ax^3+bx^2+cx+d", "ax^4+bx^3+cx^2+dx+e", "a+b*ln(x)", "a*b^x", "a*x^b",
	"a*sin(bx+c)+d", "c/(1+a*e^(-bx))",
};

/* What is fitted: v against u, after transformations, with weights sw */
static double u[ROWS], v[ROWS];

/* The polynomial of the given degree in u, by Householder reflections: q[k] u^k. The u should be
   between -1 and 1, and at least degree + 1 of them different. */
static void polynomial(int n, int degree, double q[5])
{
	static double m[ROWS][6];
	int cols = degree + 1;
	for (int i = 0; i < n; i++) {
		double w = sqrt(sw[i]);
		for (int k = 0; k < cols; k++, w *= u[i])
			m[i][k] = w;
		m[i][cols] = sqrt(sw[i]) * v[i];
	}
	for (int k = 0; k < cols; k++) {
		double norm = 0;
		for (int i = k; i < n; i++)
			norm += m[i][k] * m[i][k];
		norm = m[k][k] > 0 ? -sqrt(norm) : sqrt(norm);
		/* the reflection's vector is in column k from row k on; the diagonal is norm */
		double h = m[k][k] - norm, beta = norm * h;
		m[k][k] = h;
		for (int j = k + 1; j <= cols; j++) {
			double s = 0;
			for (int i = k; i < n; i++)
				s += m[i][k] * m[i][j];
			if (beta != 0)
				s /= beta;
			for (int i = k; i < n; i++)
				m[i][j] += s * m[i][k];
		}
		m[k][k] = norm;
	}
	for (int k = cols - 1; k >= 0; k--) {
		double s = m[k][cols];
		for (int j = k + 1; j < cols; j++)
			s -= m[k][j] * q[j];
		q[k] = s / m[k][k];
	}
}

/* Solves a p = b, a symmetric and positive, n <= 4; false if it's singular */
static bool solve(int n, double a[4][5], double *p)
{
	for (int k = 0; k < n; k++) {
		int best = k;
		for (int i = k + 1; i < n; i++)
			if (fabs(a[i][k]) > fabs(a[best][k]))
				best = i;
		if (!(fabs(a[best][k]) > 1e-300))
			return false;
		for (int j = 0; j <= n; j++) {
			double t = a[k][j];
			a[k][j] = a[best][j];
			a[best][j] = t;
		}
		for (int i = k + 1; i < n; i++) {
			double f = a[i][k] / a[k][k];
			for (int j = k; j <= n; j++)
				a[i][j] -= f * a[k][j];
		}
	}
	for (int k = n - 1; k >= 0; k--) {
		p[k] = a[k][n];
		for (int j = k + 1; j < n; j++)
			p[k] -= a[k][j] * p[j];
		p[k] /= a[k][k];
	}
	return true;
}

/* A model's value at t and, unless d is NULL, its derivatives by the parameters */
typedef double model_t(const double *p, double t, double *d);

/* p[0] sin(p[2] t) + p[1] cos(p[2] t) + p[3] */
static double sine(const double *p, double t, double *d)
{
	double s = sin(p[2] * t), c = cos(p[2] * t);
	if (d) {
		d[0] = s;
		d[1] = c;
		d[2] = t * (p[0] * c - p[1] * s);
		d[3] = 1;
	}
	return p[0] * s + p[1] * c + p[3];
}

/* p[0] / (1 + e^(-p[1] (t - p[2]))) */
static double logistic(const double *p, double t, double *d)
{
	double e = exp(-p[1] * (t - p[2])), g = isfinite(e) ? 1 / (1 + e) : 0;
	if (d) {
		double h = p[0] * g * (1 - g);
		d[0] = g;
		d[1] = h * (t - p[2]);
		d[2] = -h * p[1];
	}
	return p[0] * g;
}

/* The same in single precision, many times faster on the calculator: to get near the minimum */
static double fast_sine(const double *p, double t, double *d)
{
	ff a = ff_of((float)(p[2] * t));
	double s = ff_float(ff_sin(a)), c = ff_float(ff_cos(a));
	if (d) {
		d[0] = s;
		d[1] = c;
		d[2] = t * (p[0] * c - p[1] * s);
		d[3] = 1;
	}
	return p[0] * s + p[1] * c + p[3];
}

static double fast_logistic(const double *p, double t, double *d)
{
	double e = ff_float(ff_exp(ff_of((float)(-p[1] * (t - p[2]))))), g = isfinite(e) ? 1 / (1 + e) : 0;
	if (d) {
		double h = p[0] * g * (1 - g);
		d[0] = g;
		d[1] = h * (t - p[2]);
		d[2] = -h * p[1];
	}
	return p[0] * g;
}

static double squares(model_t *f, const double *p, int n)
{
	double s = 0;
	for (int i = 0; i < n; i++) {
		double e = v[i] - f(p, u[i], NULL);
		s += sw[i] * e * e;
	}
	return s;
}

/* The normal equations of a step: a with the right side in the last column */
static void normal(model_t *f, int np, const double *p, int n, double a[4][5])
{
	double d[4];
	memset(a, 0, sizeof(double[4][5]));
	for (int i = 0; i < n; i++) {
		double e = v[i] - f(p, u[i], d);
		for (int j = 0; j < np; j++) {
			for (int k = j; k < np; k++)
				a[j][k] += sw[i] * d[j] * d[k];
			a[j][np] += sw[i] * d[j] * e;
		}
	}
	for (int j = 0; j < np; j++)
		for (int k = 0; k < j; k++)
			a[j][k] = a[k][j];
}

/* Takes p to the nearest minimum of the squares (Levenberg-Marquardt), as near as single precision
   gets; whether there is one */
static bool descend(model_t *f, int np, double *p, int n)
{
	double lambda = 1e-3, sse = squares(f, p, n);
	/* where there is a minimum it takes 10 to 30 tries */
	for (int tries = 0; tries < 45;) {
		double a[4][5];
		normal(f, np, p, n, a);
		for (;;) {
			double b[4][5], step[4], to[4], size = 0;
			memcpy(b, a, sizeof b);
			for (int j = 0; j < np; j++)
				b[j][j] *= 1 + lambda;
			if (!solve(np, b, step))
				return false;
			for (int j = 0; j < np; j++) {
				to[j] = p[j] + step[j];
				size = fmax(size, fabs(step[j]) / (fabs(p[j]) + 1e-3));
			}
			double s = squares(f, to, n);
			tries++;
			if (isfinite(s) && s <= sse) {
				memcpy(p, to, np * sizeof *p);
				sse = s;
				lambda *= 0.1;
				if (size < 1e-5)
					return true;
				break;
			}
			/* as good as rounding errors allow */
			if (size < 1e-3)
				return true;
			lambda = lambda < 1e-9 ? 1e-6 : lambda * 10;
			if (lambda > 1e12)
				return false;
		}
	}
	return false;
}

/* Near the minimum in single precision, then to all the digits by plain steps: the squares hardly
   change there any more and can't show the way */
static bool improve(model_t *fast, model_t *f, int np, double *p, int n)
{
	if (!descend(fast, np, p, n))
		return false;
	for (int round = 0; round < 12; round++) {
		double a[4][5], step[4], size = 0;
		normal(f, np, p, n, a);
		if (!solve(np, a, step))
			return false;
		for (int j = 0; j < np; j++) {
			p[j] += step[j];
			size = fmax(size, fabs(step[j]) / (fabs(p[j]) + 1e-3));
		}
		if (!(size < 0.1))
			return false;
		if (size < 1e-11)
			break;
	}
	return true;
}

/* A sine through u (0 to 1), v: the best of many frequencies, in single precision, then improved */
static const char *fit_sine(int n, double *q)
{
	enum { STEPS = 5 };     /* for each period more over all the data; a minimum is about 2 periods wide */
	static ff fs[ROWS], fc[ROWS], s1[ROWS], c1[ROWS], fv[ROWS], fw[ROWS];
	double best = DBL_MAX, periods = n / 2.0, total = 0, one = 0, vv = 0;
	bool weights = false;
	if (periods > 50)
		periods = 50;
	for (int i = 0; i < n; i++) {
		ff t = ff_of((float)(u[i] * TWO_PI / STEPS));
		s1[i] = ff_sin(t);
		c1[i] = ff_cos(t);
		t = ff_mul(t, ff_of(STEPS / 2.0f));
		fs[i] = ff_sin(t);
		fc[i] = ff_cos(t);
		fv[i] = ff_of((float)v[i]);
		fw[i] = ff_of((float)sw[i]);
		weights |= sw[i] != 1;
		total += sw[i] * v[i] * v[i];
		vv += sw[i] * v[i];
		one += sw[i];
	}
	for (int k = 0; (k + STEPS / 2.0) / STEPS < periods; k++) {
		/* sums of sin^2, sin cos, sin, cos, sin v, cos v */
		ff ss = 0, sc = 0, s = 0, c = 0, sv = 0, cv = 0;
		for (int i = 0; i < n; i++) {
			ff si = fs[i], co = fc[i], ws = si, wc = co;
			if (weights) {
				ws = ff_mul(ws, fw[i]);
				wc = ff_mul(wc, fw[i]);
			}
			ss = ff_add(ss, ff_mul(ws, si));
			sc = ff_add(sc, ff_mul(ws, co));
			s = ff_add(s, ws);
			c = ff_add(c, wc);
			sv = ff_add(sv, ff_mul(ws, fv[i]));
			cv = ff_add(cv, ff_mul(wc, fv[i]));
			/* on to the next frequency */
			fs[i] = ff_add(ff_mul(si, c1[i]), ff_mul(co, s1[i]));
			fc[i] = ff_sub(ff_mul(co, c1[i]), ff_mul(si, s1[i]));
		}
		double S = ff_float(s), C = ff_float(c), SS = ff_float(ss), SC = ff_float(sc), SV = ff_float(sv), CV = ff_float(cv);
		double a[4][5] = {{SS, SC, S, SV}, {SC, one - SS, C, CV}, {S, C, one, vv}}, p[3];
		if (!solve(3, a, p))
			continue;
		double rest = total - p[0] * SV - p[1] * CV - p[2] * vv;
		/* of equally good ones the slowest */
		if (rest < best - total * 1e-5) {
			best = rest;
			q[0] = p[0];
			q[1] = p[1];
			q[2] = (k + STEPS / 2.0) / STEPS * TWO_PI;
			q[3] = p[2];
		}
	}
	if (best == DBL_MAX || !improve(fast_sine, sine, 4, q, n) || !(fabs(q[2]) > 0.2 * TWO_PI) ||
			fabs(q[0]) + fabs(q[1]) > 1e4)
		return "No sine curve found";
	return NULL;
}

/* A logistic curve through u (0 to 1), v: from the best of a grid of slopes and midpoints */
static const char *fit_logistic(int n, double *q)
{
	static ff fu[ROWS], fv[ROWS], fw[ROWS];
	double best = 0;
	/* fifty points or fewer are enough to start from */
	int few = 0, every = (n + 49) / 50;
	for (int i = 0; i < n; i += every) {
		fu[few] = ff_of((float)u[i]);
		fv[few] = ff_of((float)v[i]);
		fw[few++] = ff_of((float)sw[i]);
	}
	for (int k = 1; k <= 6; k++)
		for (int sign = -1; sign <= 1; sign += 2)
			for (int j = -8; j <= 16; j++) {
				double b = sign * (1 << k), m = j / 8.0;
				ff fb = ff_of((float)-b), fm = ff_of((float)m), vg = 0, gg = 0;
				for (int i = 0; i < few; i++) {
					ff e = ff_mul(fb, ff_sub(fu[i], fm));
					ff g = ff_div(FF_ONE, ff_add(FF_ONE, ff_exp(e))), wg = ff_mul(fw[i], g);
					vg = ff_add(vg, ff_mul(wg, fv[i]));
					gg = ff_add(gg, ff_mul(wg, g));
				}
				double x = ff_float(vg), y = ff_float(gg);
				/* the squares are smaller by this much than for 0 */
				if (y > 1e-12 && x * x / y > best) {
					best = x * x / y;
					q[0] = x / y;
					q[1] = b;
					q[2] = m;
				}
			}
	if (!best || !improve(fast_logistic, logistic, 3, q, n) || fabs(q[0]) > 1e4)
		return "No logistic curve: no upper limit in the data";
	return NULL;
}

/* ---- Regressions ---- */

/* The fit as it was made: a function of t = (x - x0) / scale, (ln(x) - x0) / scale for log and
   power; for exp and power it gives ln|y|. Between -1 and 1, or from 0 to 1. */
double reg_value(const reg_t *g, double x)
{
	const double *q = g->q;
	bool lnx = g->model == REG_LOG || g->model == REG_POWER;
	double t = ((lnx ? log(x) : x) - g->x0) / g->scale;
	if (g->model == REG_SINE)
		return g->y0 + g->yscale * sine(q, t, NULL);
	if (g->model == REG_LOGISTIC)
		return g->yscale * logistic(q, t, NULL);
	double y = g->y0 + q[0] + t * (q[1] + t * (q[2] + t * (q[3] + t * q[4])));
	return g->model == REG_EXP || g->model == REG_POWER ? exp(y) : y;
}

static int different(const double *a, int n, int enough)
{
	int count = 0;
	for (int i = 0; i < n && count < enough; i++) {
		int j = 0;
		while (j < i && a[j] != a[i])
			j++;
		count += j == i;
	}
	return count;
}

/* e^ln with 9 digits, also when a double can't hold it */
static void fmt_exp(char *buf, double ln)
{
	double e = floor(ln / 2.30258509299404568402);
	if (fabs(e) < 280) {
		fmt_sig(buf, exp(ln), 9);
		return;
	}
	char m[24];
	fmt_sig(m, exp(ln - e * 2.30258509299404568402), 7);
	sprintf(buf, "%se%d", m, (int)e);
}

/* Appends a number and what it multiplies, as the expression parser reads it: "+2.5x^2",
   "-1.5*10^-7*x". A term that is 0 is left out; so is a factor of 1. */
static void term(char *s, double c, int digits, const char *tail)
{
	char b[24], *e;
	fmt_sig(b, fabs(c), digits);
	if (!strcmp(b, "0"))
		return;
	s += strlen(s);
	if (c < 0)
		*s++ = '-';
	else if (s[-1] != '=')
		*s++ = '+';
	*s = 0;
	if (tail[0] && !strcmp(b, "1")) {
		strcpy(s, tail);
		return;
	}
	if ((e = strchr(b, 'e'))) {
		*e = 0;
		sprintf(s, "%s*10^%s%s%s", b, e + 1, tail[0] && tail[0] != '*' ? "*" : "", tail);
	}
	else
		sprintf(s, "%s%s", b, tail);
}

/* A polynomial's coefficients in powers of x - at: p[i] (x - at)^i. What is 0 but for rounding errors
   becomes 0. */
static void around(const reg_t *g, double at, double p[5])
{
	double size[5], move = at - g->x0;      /* size: of what is added up */
	int n = g->ncoef;
	for (int i = 0; i < n; i++) {
		p[i] = g->q[i] / pow(g->scale, i);
		size[i] = fabs(p[i]) + g->yscale / pow(g->scale, i) * 1e-2;
	}
	p[0] += g->y0;
	size[0] += fabs(g->y0);
	for (int i = 0; i < n - 1; i++)
		for (int j = n - 2; j >= i; j--) {
			p[j] += move * p[j + 1];
			size[j] += fabs(move) * size[j + 1];
		}
	for (int i = 0; i < n; i++)
		if (fabs(p[i]) < size[i] * 1e-13)
			p[i] = 0;
}

/* The fit as an equation with this many digits; at: written around x = at, or NAN for the usual
   form */
static void write_text(const reg_t *g, char *s, int digits, double at)
{
	strcpy(s, "?");        /* if it can't be written so */
	char x[40] = "x", tail[110], b[24];
	double k = g->yscale, c, p[5];
	bool moved = !isnan(at) && at != 0;
	/* "x", "(x-2010)" or, inside ln and powers, "x/2010" */
	bool lnx = g->model == REG_LOG || g->model == REG_POWER;
	if (moved) {
		fmt_sig(b, fabs(at), 9);
		if (strchr(b, 'e'))
			return;
		sprintf(x, lnx ? "%sx/%s%s" : at > 0 ? "%sx-%s%s" : "%sx+%s%s", g->model == REG_LOG ? "" : "(",
			b, g->model == REG_LOG ? "" : ")");
	}
	double x0 = moved ? at : 0, d = ((lnx ? moved ? log(at) : 0 : x0) - g->x0) / g->scale;
	/* s starts with "=", so that the first term gets no "+"; it is removed at the end */
	strcpy(s, "=");
	switch (g->model) {
	case REG_LINEAR:
	case REG_QUADRATIC:
	case REG_CUBIC:
	case REG_QUARTIC:
		around(g, x0, p);
		for (int i = g->ncoef - 1; i >= 0; i--) {
			if (i > 1)
				sprintf(tail, "%s^%d", x, i);
			else
				strcpy(tail, i ? x : "");
			term(s, p[i], digits, tail);
		}
		break;
	case REG_LOG:
		sprintf(tail, "ln(%s)", x);
		term(s, g->y0 + g->q[0] + g->q[1] * d, digits, "");
		term(s, g->q[1] / g->scale, digits, tail);
		break;
	case REG_EXP:
	case REG_POWER:
		c = exp(g->y0 + g->q[0] + g->q[1] * d);
		if (g->model == REG_EXP) {
			fmt_sig(b, exp(g->q[1] / g->scale), digits);
			/* a base far from 1, or so near that digits are lost, is written as a power of e */
			if (strchr(b, 'e') || !strcmp(b, "0") || fabs(g->q[1] / g->scale) < 1e-4) {
				char in[60] = "=";
				term(in, g->q[1] / g->scale, digits, x);
				sprintf(tail, "exp(%s)", in + 1);
			}
			else
				sprintf(tail, "%s^%s", b, x);
		}
		else {
			char in[40] = "=";
			term(in, g->q[1] / g->scale, digits, "");
			sprintf(tail, in[1] == '-' || strchr(in, '*') ? "%s^(%s)" : "%s^%s", x, in[1] ? in + 1 : "0");
		}
		term(s, c, digits, "");
		sprintf(s + strlen(s), "*%s", tail);
		break;
	case REG_SINE: {
		double w = g->q[2] / g->scale, c = atan2(g->q[1], g->q[0]) + g->q[2] * d;
		c -= floor(c / TWO_PI + 0.5) * TWO_PI;
		char in[60] = "=";
		term(in, w, digits, x);
		term(in, c, digits, "");
		sprintf(tail, "sin(%s)", in + 1);
		term(s, k * sqrt(g->q[0] * g->q[0] + g->q[1] * g->q[1]), digits, tail);
		term(s, g->y0 + k * g->q[3], digits, "");
		break;
	}
	case REG_LOGISTIC: {
		/* around its middle, where a = 1, the other form needs no huge or tiny a */
		char in[60] = "=";
		if (!isnan(at)) {
			at = g->x0 + g->scale * g->q[2];
			fmt_sig(b, fabs(at), digits);
			sprintf(x, at < 0 ? "(x+%s)" : "(x-%s)", b);
		}
		if (strchr(x, 'e'))
			return;
		term(in, -g->q[1] / g->scale, digits, x);
		term(s, k * g->q[0], digits, "");
		strcat(s, "/(1+");
		if (isnan(at)) {
			c = exp(g->q[1] * (g->q[2] + g->x0 / g->scale));
			fmt_sig(b, c, digits);
			if (!strcmp(b, "0"))
				return;
			strcat(s, "=");
			term(s, c, digits, "*");
			char *e = strchr(s + 1, '=');
			memmove(e, e + 1, strlen(e));
		}
		sprintf(s + strlen(s), "exp(%s))", in + 1);
		break;
	}
	default:
		break;
	}
	if (!s[1])
		strcpy(s, "=0");
	memmove(s, s + 1, strlen(s));
}

/* How far an equation is from the fit, at some x across the data: in double precision, for trace,
   and as it's drawn */
static void text_error(const reg_t *g, const char *s, double lo, double hi, double *exact, double *drawn)
{
	expr_t e;
	const char *err;
	int pos;
	*exact = *drawn = DBL_MAX;
	if (strlen(s) > TEXT_MAX || expr_compile(&e, s, &err, &pos))
		return;
	double a = 0, b = 0;
	for (int i = 0; i <= 10; i++) {
		double x = lo + (hi - lo) * i / 10, y = reg_value(g, x), j[3];
		expr_eval_jet(&e, x, 0, j);
		float f = ff_float(expr_eval(&e, ff_of((float)x)));
		/* rounding x itself to single precision moves it along the curve, which isn't seen */
		double near = reg_value(g, (float)x);
		if (!isfinite(j[0]) || !isfinite(f))
			return;
		a = fmax(a, fabs(j[0] - y));
		b = fmax(b, fabs(f - near));
	}
	*exact = a;
	*drawn = b;
}

/* Writes the equation: in the usual form if that is exact enough. Powers of large x, such as years,
   lose too much in the drawing's single precision; then around the middle of the data, which also
   needs fewer digits. */
static void choose_text(reg_t *g, double lo, double hi, double range)
{
	char s[400];
	double best = DBL_MAX, mid = (lo + hi) / 2, step = hi > lo ? nice_step((hi - lo) / 10) : 1;
	double at = floor(mid / step + 0.5) * step;
	g->text[0] = 0;
	for (int k = 0; k < 2; k++)
		for (int digits = 10; digits >= 4; digits--) {
			double exact, drawn;
			write_text(g, s, digits, k ? at : NAN);
			text_error(g, s, lo, hi, &exact, &drawn);
			if (exact < DBL_MAX && fmax(exact, drawn) < best) {
				best = fmax(exact, drawn);
				strcpy(g->text, s);
			}
			if (exact < range * 1e-5 && drawn < range * 1e-3) {
				strcpy(g->text, s);
				return;
			}
		}
}

/* The coefficients of the usual formula */
static void coefficients(reg_t *g)
{
	const double *q = g->q;
	double t0 = -g->x0 / g->scale;
	int n = g->ncoef;
	switch (g->model) {
	case REG_LINEAR:
	case REG_QUADRATIC:
	case REG_CUBIC:
	case REG_QUARTIC: {
		double p[5];
		around(g, 0, p);
		for (int i = 0; i < n; i++)
			g->c[n - 1 - i] = p[i];
		break;
	}
	case REG_LOG:
		g->c[0] = g->y0 + q[0] + q[1] * t0;
		g->c[1] = q[1] / g->scale;
		break;
	case REG_EXP:
		g->c[0] = exp(g->y0 + q[0] + q[1] * t0);
		g->c[1] = exp(q[1] / g->scale);
		break;
	case REG_POWER:
		g->c[0] = exp(g->y0 + q[0] + q[1] * t0);
		g->c[1] = q[1] / g->scale;
		break;
	case REG_SINE:
		g->c[0] = g->yscale * sqrt(q[0] * q[0] + q[1] * q[1]);
		g->c[1] = q[2] / g->scale;
		g->c[2] = atan2(q[1], q[0]) + q[2] * t0;
		g->c[2] -= floor(g->c[2] / TWO_PI + 0.5) * TWO_PI;
		g->c[3] = g->y0 + g->yscale * q[3];
		break;
	default:
		g->c[0] = exp(q[1] * (q[2] - t0));
		g->c[1] = q[1] / g->scale;
		g->c[2] = g->yscale * q[0];
	}
	for (int i = 0; i < n; i++)
		fmt_sig(g->ctext[i], g->c[i], 9);
	if (g->model == REG_EXP || g->model == REG_POWER)
		fmt_exp(g->ctext[0], g->y0 + q[0] + q[1] * t0);
	if (g->model == REG_LOGISTIC)
		fmt_exp(g->ctext[0], q[1] * (q[2] - t0));
}

void stat_regress(reg_t *g, reg_model_t model, int lx, int ly, int lf)
{
	static const unsigned char coefs[REGS] = {2, 3, 4, 5, 2, 2, 2, 4, 3};
	bool lnx = model == REG_LOG || model == REG_POWER, lny = model == REG_EXP || model == REG_POWER;
	bool curve = model == REG_SINE || model == REG_LOGISTIC;
	memset(g, 0, sizeof *g);
	g->model = model;
	g->ncoef = coefs[model];
	g->r = g->r2 = NAN;
	int n = g->n = stat_collect(lx, ly, lf, &g->skipped);
	if (n < 0) {
		g->n = 0;
		g->err = "A frequency is negative";
		return;
	}
	static const char *const few[] = {
		"No data", "Needs 2 different x", "Needs 2 different x", "Needs 3 different x", "Needs 4 different x", "Needs 5 different x",
	};
	int need = model == REG_SINE ? 5 : model == REG_LOGISTIC ? 4 : g->ncoef;
	if (!n || different(sx, n, need) < need) {
		g->err = few[n ? need : 0];
		return;
	}

	double lo = DBL_MAX, hi = -DBL_MAX, xlo = DBL_MAX, xhi = -DBL_MAX, ylo = DBL_MAX, yhi = -DBL_MAX, weight = 0;
	for (int i = 0; i < n; i++) {
		if (lnx && sx[i] <= 0) {
			g->err = "Needs x > 0 everywhere";
			return;
		}
		if (lny && sy[i] <= 0) {
			g->err = "Needs y > 0 everywhere";
			return;
		}
		u[i] = lnx ? log(sx[i]) : sx[i];
		v[i] = lny ? log(sy[i]) : sy[i];
		xlo = fmin(xlo, sx[i]);
		xhi = fmax(xhi, sx[i]);
		ylo = fmin(ylo, sy[i]);
		yhi = fmax(yhi, sy[i]);
		lo = fmin(lo, u[i]);
		hi = fmax(hi, u[i]);
		weight += sw[i];
	}
	/* Around the mean of y, but a logistic curve starts from 0; x from -1 to 1, or 0 to 1 */
	double mean = 0, size = 0, total = 0, rest = 0;
	for (int i = 0; i < n; i++)
		mean += sw[i] / weight * v[i];
	g->y0 = model == REG_LOGISTIC ? 0 : mean;
	for (int i = 0; i < n; i++) {
		total += sw[i] * (v[i] - mean) * (v[i] - mean);
		size = fmax(size, fabs(v[i] - g->y0));
	}
	g->yscale = size > 0 ? size : 1;
	g->x0 = curve ? lo : lo + (hi - lo) / 2;
	g->scale = curve ? hi - lo : (hi - lo) / 2;
	for (int i = 0; i < n; i++) {
		u[i] = (u[i] - g->x0) / g->scale;
		v[i] = (v[i] - g->y0) / (curve ? g->yscale : 1);
	}

	/* What varies by no more than rounding errors is constant */
	bool flat = size <= fabs(mean) * 1e-14;
	if (curve && flat)
		g->err = "All y are the same";
	else if (model == REG_SINE)
		g->err = fit_sine(n, g->q);
	else if (model == REG_LOGISTIC)
		g->err = fit_logistic(n, g->q);
	else if (!flat)
		polynomial(n, g->ncoef - 1, g->q);
	if (g->err)
		return;
	if (model == REG_SINE && g->q[2] < 0) {
		g->q[2] = -g->q[2];
		g->q[0] = -g->q[0];
	}

	double k = curve ? g->yscale : 1;
	for (int i = 0; i < n; i++) {
		const double *q = g->q;
		double t = u[i], f = model == REG_SINE ? sine(q, t, NULL) : model == REG_LOGISTIC ? logistic(q, t, NULL) :
			q[0] + t * (q[1] + t * (q[2] + t * (q[3] + t * q[4])));
		rest += sw[i] * k * k * (v[i] - f) * (v[i] - f);
	}
	if (!flat) {
		g->r2 = fmax(0, 1 - rest / total);
		if (g->ncoef == 2)
			g->r = g->q[1] < 0 ? -sqrt(g->r2) : sqrt(g->r2);
	}
	coefficients(g);
	choose_text(g, xlo, xhi, yhi > ylo ? yhi - ylo : fmax(fabs(yhi), 1e-3));
	if (!g->text[0])
		g->err = "The numbers are too large to draw";
}

/* ---- Histograms ---- */

bool stat_bins(bins_t *b, int lx, int lf, double start, double width)
{
	int n = stat_collect(lx, -1, lf, NULL);
	b->n = 0;
	b->most = 0;
	if (n <= 0)
		return false;
	double lo = sx[0], hi = sx[0], count = 0;
	for (int i = 0; i < n; i++) {
		lo = fmin(lo, sx[i]);
		hi = fmax(hi, sx[i]);
		count += sw[i];
	}
	if (!(width > 0)) {
		/* the round width nearest to what makes log2(n) + 1 bins (Sturges) */
		width = hi > lo ? nice_step(0.7 * (hi - lo) / (log(fmax(count, 2)) / 0.693147180559945309417 + 1)) : 1;
		start = floor(lo / width + 1e-9) * width;
	}
	else if (start > lo || (lo - start) / width >= 1)
		/* the bins before the first value aren't needed */
		start += floor((lo - start) / width + 1e-9) * width;
	b->start = start;
	b->width = width;
	double last = floor((hi - start) / width + 1e-9);
	if (!(last < BINS_MAX))
		return false;
	b->n = (int)last + 1;
	for (int i = 0; i < b->n; i++)
		b->count[i] = 0;
	for (int i = 0; i < n; i++) {
		int k = (int)floor((sx[i] - start) / width + 1e-9);
		b->count[k < 0 ? 0 : k] += sw[i];
	}
	for (int i = 0; i < b->n; i++)
		b->most = fmax(b->most, b->count[i]);
	return true;
}
