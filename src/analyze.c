#include "analyze.h"
#include "view.h"
#include <math.h>
#include <string.h>

/* Nodes 0..segments at xmin + (i - 1/2) dx: half a pixel off the window's edges, so that they miss
   the round numbers where roots and poles like to be */
#define MAX_SEGMENTS (PLOT_W + 1)
static int segments;

typedef struct {
	double v[3];
} jet_t;

static an_curve_t curve[AN_CURVES];
static int ncurves;
static double x0, dx, xlo, xhi;

/* The samples of the last few curves used */
#define SLOTS 8
static struct {
	int curve, used;
	jet_t v[MAX_SEGMENTS + 1];
	signed char have[MAX_SEGMENTS + 1];     /* derivatives known, -1: none */
} cache[SLOTS];
static int clock;

void an_reset(const an_curve_t *curves, int n, double xmin, double xmax)
{
	memcpy(curve, curves, n * sizeof *curve);
	ncurves = n;
	segments = plot_w + 1;
	xlo = xmin;
	xhi = xmax;
	dx = (xmax - xmin) / plot_w;
	x0 = xmin - dx / 2;
	clock = 0;
	for (int i = 0; i < SLOTS; i++) {
		cache[i].curve = -1;
		cache[i].used = 0;
	}
}

static bool usable(int c)
{
	return c >= 0 && c < ncurves && curve[c].f;
}

double an_eps(void)
{
	return dx * 1e-6;
}

static double node_x(int i)
{
	return x0 + i * dx;
}

static void value(const an_curve_t *c, double x, int order, double *v)
{
	expr_member = c->member;
	expr_eval_jet(c->f, x, order, v);
}

/* The function under study is curve c, minus curve o if o >= 0 */
static void eval(int c, int o, double x, int order, double *v)
{
	value(&curve[c], x, order, v);
	if (o >= 0) {
		double w[3];
		value(&curve[o], x, order, w);
		for (int k = 0; k <= order; k++)
			v[k] -= w[k];
	}
}

static const double *sample(int c, int i, int order)
{
	int s = 0;
	for (int k = 0; k < SLOTS; k++) {
		if (cache[k].curve == c) {
			s = k;
			break;
		}
		if (cache[k].used < cache[s].used)
			s = k;
	}
	if (cache[s].curve != c) {
		cache[s].curve = c;
		memset(cache[s].have, -1, sizeof cache[s].have);
	}
	cache[s].used = ++clock;
	if (cache[s].have[i] < order) {
		value(&curve[c], node_x(i), order, cache[s].v[i].v);
		cache[s].have[i] = order;
	}
	return cache[s].v[i].v;
}

static void node(int c, int o, int i, int order, double *v)
{
	memcpy(v, sample(c, i, order), (order + 1) * sizeof *v);
	if (o >= 0) {
		const double *w = sample(o, i, order);
		for (int k = 0; k <= order; k++)
			v[k] -= w[k];
	}
}

/* Brent's method on derivative k, whose values fa and fb at a and b have opposite signs. At a
   jump or a pole it ends at the discontinuity: the caller checks the values there. */
static double refine(int c, int o, int k, double a, double fa, double b, double fb)
{
	double p = a, fp = fa, d = b - a, e = d, v[3];
	for (int n = 0; n < 100; n++) {
		if ((fb > 0) == (fp > 0)) {
			p = a, fp = fa;
			d = e = b - a;
		}
		if (fabs(fp) < fabs(fb)) {
			a = b, b = p, p = a;
			fa = fb, fb = fp, fp = fa;
		}
		double tol = 2.3e-16 * fabs(b) + dx * 1e-14, m = (p - b) / 2;
		if (fabs(m) <= tol || fb == 0)
			break;
		if (fabs(e) < tol || fabs(fa) <= fabs(fb) || !isfinite(fa))
			d = e = m;
		else {
			double s = fb / fa, q, r;
			if (a == p) {
				r = 2 * m * s;
				q = 1 - s;
			}
			else {
				double t = fa / fp, u = fb / fp;
				r = s * (2 * m * t * (t - u) - (b - a) * (u - 1));
				q = (t - 1) * (u - 1) * (s - 1);
			}
			if (r > 0)
				q = -q;
			else
				r = -r;
			if (2 * r < fmin(3 * m * q - fabs(tol * q), fabs(e * q)))
				e = d, d = r / q;
			else
				d = e = m;
		}
		a = b, fa = fb;
		b += fabs(d) > tol ? d : m > 0 ? tol : -tol;
		eval(c, o, b, k, v);
		if (isnan(v[k])) {
			/* the corner of abs: that is the point */
			break;
		}
		fb = v[k];
	}
	return b;
}

/* 0 instead of the 1e-18 that comes out of adding up steps */
static double snap(double x)
{
	return fabs(x) < dx * 1e-9 ? 0 : x;
}

/* A root between a and b, where f has opposite signs */
static int cross(int c, int o, double a, double fa, double b, double fb, double *out)
{
	double v[3], x = snap(refine(c, o, 0, a, fa, b, fb));
	eval(c, o, x, 0, v);
	if (!(fabs(v[0]) <= 1e-4 * fmax(fabs(fa), fabs(fb))))
		return 0;       /* a jump or a pole */
	out[0] = x;
	return 1;
}

/* An extremum between a and b, where f' (va[1], vb[1]) has opposite signs */
static int turn(int c, int o, double a, const double *va, double b, const double *vb, double *out)
{
	double v[3], x = snap(refine(c, o, 1, a, va[1], b, vb[1]));
	eval(c, o, x, 0, v);
	/* f' keeps its sign on each side, so f can't have moved much more than f'(a) says, except
	   at a pole (1/x^2) or a jump */
	double h = 8 * (b - a);
	if (!(fabs(v[0] - va[0]) <= fabs(va[1]) * h && fabs(v[0] - vb[0]) <= fabs(vb[1]) * h))
		return 0;
	out[0] = x;
	return 1;
}

/* f is defined at only one end of the segment: a root if its domain ends on the axis (sqrt) */
static int domain_end(int c, int o, double a, double b, bool b_defined, double f, double *out)
{
	double in = b_defined ? b : a, no = b_defined ? a : b, v[3];
	for (int n = 0; n < 60; n++) {
		double m = (in + no) / 2;
		eval(c, o, m, 0, v);
		if (isfinite(v[0]))
			in = m;
		else
			no = m;
	}
	in = snap(in);
	eval(c, o, in, 0, v);
	if (!(fabs(v[0]) <= 1e-6 * fabs(f)))
		return 0;
	out[0] = in;
	return 1;
}

/* The points in segment i, from left to right; its left node belongs to it, not its right one */
static int segment(int c, an_kind_t kind, int o, int i, double *out)
{
	double va[3], vb[3], a = node_x(i), b = node_x(i + 1), w = xhi - xlo;
	int order = kind == AN_INFLECTION ? 2 : 1;
	if (kind != AN_CROSS)
		o = -1;
	node(c, o, i, order, va);
	node(c, o, i + 1, order, vb);
	bool fina = isfinite(va[0]), finb = isfinite(vb[0]);

	if (kind == AN_ROOT || kind == AN_CROSS) {
		double fa = va[0], fb = vb[0];
		if (fina != finb)
			return domain_end(c, o, a, b, finb, finb ? fb : fa, out);
		if (!fina || (fa == 0 && fb == 0))
			return 0;
		if (fa == 0) {
			out[0] = snap(a);
			return 1;
		}
		if (fb == 0)
			return 0;
		if ((fa > 0) != (fb > 0))
			return cross(c, o, a, fa, b, fb, out);
		/* Same sign, but it turns towards the axis in between: touches it, or crosses twice */
		if (!(fa > 0 ? va[1] < 0 && vb[1] > 0 : va[1] > 0 && vb[1] < 0))
			return 0;
		double x, v[3];
		if (!turn(c, o, a, va, b, vb, &x))
			return 0;
		eval(c, o, x, 0, v);
		if (fabs(v[0]) <= 1e-7 * fmax(fabs(fa), fabs(fb))) {
			out[0] = x;
			return 1;
		}
		if ((v[0] > 0) == (fa > 0))
			return 0;
		int n = cross(c, o, a, fa, x, v[0], out);
		return n + cross(c, o, x, v[0], b, fb, out + n);
	}

	int k = kind == AN_EXTREMUM ? 1 : 2;
	if (!fina || !finb || !isfinite(va[k]) || !isfinite(vb[k]))
		return 0;
	/* Rounding noise in the derivative of a constant (sin(x)^2+cos(x)^2) is zero */
	double noise = (k == 1 ? 1e-14 / w : 2e-13 / (w * w)) * fmax(fabs(va[0]), fabs(vb[0]));
	if (fabs(va[k]) <= noise)
		va[k] = 0;
	if (fabs(vb[k]) <= noise || vb[k] == 0)
		return 0;       /* the next segment's, or flat */
	if (va[k] == 0) {
		double v[3];
		eval(c, -1, a - dx / 2, k, v);
		if (!(fabs(v[k]) > noise) || (v[k] > 0) == (vb[k] > 0))
			return 0;
		out[0] = snap(a);
		return 1;
	}
	if ((va[k] > 0) == (vb[k] > 0))
		return 0;
	if (k == 1)
		return turn(c, -1, a, va, b, vb, out);
	double v[3], x = snap(refine(c, -1, 2, a, va[2], b, vb[2]));
	eval(c, -1, x, 2, v);
	if (!(fabs(v[2]) <= 1e-4 * fmax(fabs(va[2]), fabs(vb[2]))))
		return 0;
	out[0] = x;
	return 1;
}

bool an_next(int c, an_kind_t kind, int o, double x, int dir, double limit, double *found)
{
	if (!usable(c) || (kind == AN_CROSS && !usable(o)))
		return false;
	double pos = (x - x0) / dx, eps = an_eps();
	/* one segment early, for a point just at the boundary */
	int i = pos < 0 ? 0 : pos > segments - 1 ? segments - 1 : (int)pos;
	i -= dir;
	if (i < 0)
		i = 0;
	if (i >= segments)
		i = segments - 1;
	for (; i >= 0 && i < segments; i += dir) {
		if ((dir > 0 && node_x(i) > limit) || (dir < 0 && node_x(i + 1) < limit))
			return false;
		double r[2];
		int n = segment(c, kind, o, i, r);
		for (int j = 0; j < n; j++) {
			double p = r[dir > 0 ? j : n - 1 - j];
			if ((p - x) * dir <= eps || p < xlo - eps || p > xhi + eps)
				continue;
			if ((p - limit) * dir > 0)
				return false;
			*found = p;
			return true;
		}
	}
	return false;
}

bool an_nearest(int c, an_kind_t kind, int o, double x, double *found)
{
	double r, l;
	bool right = an_next(c, kind, o, x - 2 * an_eps(), 1, xhi + dx, &r);
	/* nothing further away than that on the other side is of interest */
	bool left = an_next(c, kind, o, x, -1, right ? x - fabs(r - x) : xlo - dx, &l);
	if (left)
		*found = l;
	else if (right)
		*found = r;
	return left || right;
}

bool an_is_max(int c, double x)
{
	double a[3], m[3];
	eval(c, -1, x - dx * 1e-2, 1, a);
	eval(c, -1, x, 0, m);
	return isfinite(a[1]) ? a[1] > 0 : a[0] < m[0];
}

/* Gauss-Kronrod, 7 and 15 points: abscissae and weights */
static const double gk_x[8] = {
	0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
	0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
	0.586087235467691130294144691693013, 0.405845151377397166906606412076961,
	0.207784955007898467600689403773245, 0,
};
static const double gk_w[8] = {
	0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
	0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
	0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
	0.204432940075298892414161999234649, 0.209482141084727828012999174891714,
};
static const double g_w[4] = {
	0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
	0.381830050505118944950369775488975, 0.417959183673469387755102040816327,
};

static double height(const an_curve_t *f, const an_curve_t *g, double x)
{
	double v[3], w[3];
	value(f, x, 0, v);
	if (!g)
		return v[0];
	value(g, x, 0, w);
	return v[0] - w[0];
}

static double gk(const an_curve_t *f, const an_curve_t *g, double a, double b, double *err)
{
	double c = (a + b) / 2, h = (b - a) / 2, k = 0, s = 0;
	for (int i = 0; i < 8; i++) {
		double y = height(f, g, c + h * gk_x[i]);
		if (i < 7)
			y += height(f, g, c - h * gk_x[i]);
		k += gk_w[i] * y;
		if (i & 1)
			s += g_w[i / 2] * y;
	}
	*err = fabs(k - s) * fabs(h);
	return k * h;
}

an_area_t an_area(const an_curve_t *f, const an_curve_t *g, double a, double b, int effort, double *area)
{
	/* Intervals still to do, the leftmost on top; each is halved until its error is small */
	enum { PANELS = 4, DEPTH = 24 };
	struct { double a, b; int depth; } todo[PANELS + DEPTH + 1];
	int n = 0, used = 0;
	double sum = 0, bad = 0, total = 0, err;
	*area = 0;
	if (a == b)
		return AN_OK;
	for (int i = PANELS - 1; i >= 0; i--) {
		todo[n].a = a + (b - a) * i / PANELS;
		todo[n].b = i == PANELS - 1 ? b : a + (b - a) * (i + 1) / PANELS;
		todo[n++].depth = 0;
	}
	while (n) {
		n--;
		double l = todo[n].a, r = todo[n].b;
		int depth = todo[n].depth;
		double k = gk(f, g, l, r, &err);
		if (!isfinite(k))
			return AN_UNDEFINED;
		if (err <= 1e-11 * fmax(fabs(k), total) + 1e-15 || depth >= DEPTH || used >= effort) {
			sum += k;
			total += fabs(k);
			if (err > 1e-9 * fmax(fabs(k), total))
				bad += err;
			continue;
		}
		used++;
		todo[n].a = (l + r) / 2, todo[n].b = r, todo[n++].depth = depth + 1;
		todo[n].a = l, todo[n].b = (l + r) / 2, todo[n++].depth = depth + 1;
	}
	*area = sum;
	return bad <= 1e-9 * total + 1e-15 ? AN_OK : bad <= 1e-3 * total ? AN_ROUGH : AN_UNDEFINED;
}
