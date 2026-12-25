// Host test of derivatives, points of interest, areas, number formats and window limits:
// cc -O1 -o /tmp/test_analyze tools/test_analyze.c -lm && /tmp/test_analyze
#include "../src/ff.c"
#include "../src/expr.c"
#include "../src/num.c"
#include "../src/view.c"
#undef PI
#include "../src/analyze.c"
#include <stdio.h>

static int fails;
#define PI 3.14159265358979323846
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static expr_t E[AN_CURVES];

static expr_t *comp(int i, const char *s)
{
	const char *err;
	int pos;
	if (expr_compile(&E[i], s, &err, &pos)) {
		printf("FAIL %s: %s\n", s, err);
		fails++;
	}
	return &E[i];
}

static bool near(double a, double b, double tol)
{
	return fabs(a - b) <= tol * (1 + fabs(b));
}

/* The derivatives against central differences of the value */
static void jets(void)
{
	static const char *f[] = {
		"3sin(x)", "cos(2x)", "tan(x/3)", "asin(x/9)", "acos(x/9)", "atan(x)", "sinh(x)", "cosh(x)",
		"tanh(x)", "sqrt(x+9)", "abs(x)", "ln(x+9)", "log(x+9)", "exp(-x^2/30)", "x^3", "x^-2",
		"x^2.5", "2^x", "(x+9)^x", "x^2/(x+7)", "1/x", "-x*sin(x)^2", "(x+9)^(x/2)", "5", "e^(2x)",
		"x^17", "sin(cos(x))", "floor(x)*x",
	};
	static const double xs[] = {-2.3, -0.7, 0.3, 1.1, 2.6};
	for (unsigned i = 0; i < sizeof f / sizeof *f; i++)
		for (int j = 0; j < 5; j++) {
			double x = xs[j], v[3], a[3], b[3], h = 1e-5;
			expr_t *e = comp(0, f[i]);
			expr_eval_jet(e, x, 2, v);
			expr_eval_jet(e, x - h, 1, a);
			expr_eval_jet(e, x + h, 1, b);
			float s = ff_float(expr_eval(e, ff_of(x)));
			CHECK(isfinite(s) == isfinite(v[0]), "%s at %g: single %g, double %g", f[i], x, s, v[0]);
			if (!isfinite(v[0]))
				continue;
			CHECK(near(s, v[0], 2e-5), "%s at %g: single %g, double %g", f[i], x, s, v[0]);
			CHECK(near(v[1], (b[0] - a[0]) / (2 * h), 1e-6), "%s' at %g: %g", f[i], x, v[1]);
			CHECK(near(v[2], (b[1] - a[1]) / (2 * h), 1e-6), "%s'' at %g: %g", f[i], x, v[2]);
		}
}

/* All the points of a kind in the window, from both directions, against the expected list */
static void points(const char *f, an_kind_t kind, const char *g, double lo, double hi, int n, const double *want)
{
	const expr_t *c[AN_CURVES] = {comp(0, f), g ? comp(1, g) : NULL};
	for (int dir = 1; dir >= -1; dir -= 2) {
		an_reset(c, lo, hi);
		double x = dir > 0 ? lo - 1 : hi + 1;
		int k = 0;
		while (k < 100 && an_next(0, kind, 1, x, dir, dir * 1e9, &x)) {
			int w = dir > 0 ? k : n - 1 - k;
			if (k < n)
				CHECK(fabs(x - want[w]) <= 1e-8 * (1 + fabs(want[w])), "%s kind %d: %.12g, want %.12g", f, kind, x, want[w]);
			else
				printf("     extra %.12g\n", x);
			k++;
		}
		CHECK(k == n, "%s kind %d [%g,%g] dir %d: %d points, want %d", f, kind, lo, hi, dir, k, n);
	}
}
#define P(f, kind, g, lo, hi, ...) do { static const double w[] = {__VA_ARGS__}; \
	points(f, kind, g, lo, hi, sizeof w / sizeof *w, w); } while (0)
#define NONE(f, kind, g, lo, hi) points(f, kind, g, lo, hi, 0, NULL)

static void find(void)
{
	P("3sin(x)", AN_ROOT, 0, -10, 10, -3*PI, -2*PI, -PI, 0, PI, 2*PI, 3*PI);
	P("3sin(x)", AN_EXTREMUM, 0, -5, 5, -1.5*PI, -PI/2, PI/2, 1.5*PI);
	P("3sin(x)", AN_INFLECTION, 0, -5, 5, -PI, 0, PI);
	P("x^2/4-3", AN_ROOT, 0, -10, 10, -sqrt(12), sqrt(12));
	P("x^2-2x+1", AN_ROOT, 0, -10, 10, 1);          /* touches */
	P("(x-0.1)^2", AN_ROOT, 0, -7, 13, 0.1);
	P("abs(x-1)", AN_ROOT, 0, -10, 10, 1);
	P("abs(x-1)", AN_EXTREMUM, 0, -10, 10, 1);
	P("abs(x)", AN_EXTREMUM, 0, -10, 10, 0);
	P("abs(x)", AN_ROOT, 0, -9.974747, 10.025253, 0);
	P("x^2-0.0001", AN_ROOT, 0, -10, 10, -0.01, 0.01);      /* two in one column */
	P("tan(x)", AN_ROOT, 0, -5, 5, -PI, 0, PI);     /* and not its poles */
	NONE("tan(x)", AN_EXTREMUM, 0, -5, 5);
	NONE("1/x", AN_ROOT, 0, -10, 10);
	NONE("1/x", AN_INFLECTION, 0, -10, 10);
	NONE("1/x^2", AN_EXTREMUM, 0, -10, 10);
	NONE("1/(x-0.01)^2", AN_EXTREMUM, 0, -10, 10);
	NONE("floor(x)-0.5", AN_ROOT, 0, -9.7, 10.2);
	NONE("x^2+1", AN_ROOT, 0, -10, 10);
	NONE("2x+1", AN_INFLECTION, 0, -10, 10);
	NONE("5", AN_EXTREMUM, 0, -10, 10);
	NONE("0*x", AN_ROOT, 0, -10, 10);
	NONE("sin(x)^2+cos(x)^2", AN_EXTREMUM, 0, -10, 10);
	NONE("sin(x)^2+cos(x)^2", AN_INFLECTION, 0, -10, 10);
	P("sqrt(x)", AN_ROOT, 0, -10, 10, 0);
	P("sqrt(x-2)", AN_ROOT, 0, -10, 10, 2);
	P("sqrt(3-x)", AN_ROOT, 0, -10, 10, 3);
	P("ln(x)", AN_ROOT, 0, -10, 10, 1);
	P("x*ln(x)", AN_ROOT, 0, -10, 10, 1);           /* undefined at 0 */
	P("x*ln(x)", AN_EXTREMUM, 0, -10, 10, exp(-1));
	P("x^3", AN_ROOT, 0, -10, 10, 0);
	P("x^3", AN_INFLECTION, 0, -10, 10, 0);
	NONE("x^3", AN_EXTREMUM, 0, -10, 10);
	NONE("x^4", AN_INFLECTION, 0, -10, 10);
	P("x^9", AN_ROOT, 0, -10, 10, 0);
	P("exp(-x^2/2)", AN_INFLECTION, 0, -10, 10, -1, 1);
	P("x^2", AN_CROSS, "x+2", -10, 10, -1, 2);
	P("x^2", AN_CROSS, "2x-1", -10, 10, 1);         /* tangent */
	P("tan(x)", AN_CROSS, "1", -4, 4, -3*PI/4, PI/4, 5*PI/4);
	P("x", AN_ROOT, 0, -99, 99, 0);                 /* integer pixels */
	P("x-5", AN_ROOT, 0, 4.9997, 5.0004, 5);        /* zoomed far in */
	P("cos(x)", AN_EXTREMUM, 0, -1e-3, 1e-3, 0);

	const expr_t *c[AN_CURVES] = {comp(0, "3sin(x)")};
	double x = 0;
	an_reset(c, -10, 10);
	CHECK(an_nearest(0, AN_ROOT, -1, 3, &x) && near(x, PI, 1e-13), "nearest right %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, 3.3, &x) && near(x, PI, 1e-13), "nearest left %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, x, &x) && near(x, PI, 1e-13), "nearest here %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, 0, &x) && x == 0, "nearest zero %g", x);
	CHECK(an_nearest(0, AN_EXTREMUM, -1, 1, &x) && an_is_max(0, x), "max");
	CHECK(an_nearest(0, AN_EXTREMUM, -1, -1, &x) && !an_is_max(0, x), "min");
	c[0] = comp(0, "2-abs(x)");
	an_reset(c, -10, 10);
	CHECK(an_nearest(0, AN_EXTREMUM, -1, 1, &x) && an_is_max(0, x), "corner max");
}

static void areas(void)
{
	static const struct { const char *f, *g; double a, b, want; an_area_t st; } t[] = {
		{"sin(x)", 0, 0, PI, 2, AN_OK}, {"sin(x)", 0, PI, 0, -2, AN_OK}, {"x^2", 0, -1, 2, 3, AN_OK},
		{"x+2", "x^2", -1, 2, 4.5, AN_OK}, {"abs(x)", 0, -1.3, 2.1, 0.845 + 2.205, AN_OK},
		{"sqrt(x)", 0, 0, 4, 16. / 3, AN_OK}, {"exp(-x^2)", 0, -20, 20, 1.7724538509055160273, AN_OK},
		{"sin(x)", 0, -3, 3, 0, AN_OK}, {"x", 0, 2, 2, 0, AN_OK},
		{"1/x", 0, -1, 2, 0, AN_UNDEFINED}, {"1/x^2", 0, -1, 2, 0, AN_UNDEFINED},
		{"ln(x)", 0, -1, 2, 0, AN_UNDEFINED}, {"tan(x)", 0, 1, 2, 0, AN_UNDEFINED},
	};
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
		double a;
		an_area_t s = an_area(comp(0, t[i].f), t[i].g ? comp(1, t[i].g) : NULL, t[i].a, t[i].b, 150, &a);
		CHECK(s == t[i].st, "area %s: status %d (%.12g)", t[i].f, s, a);
		if (t[i].st == AN_OK)
			CHECK(near(a, t[i].want, 1e-9), "area %s: %.12g, want %.12g", t[i].f, a, t[i].want);
	}
}

static void sig(double v, int n, const char *want)
{
	char b[40];
	fmt_sig(b, v, n);
	CHECK(!strcmp(b, want), "fmt_sig(%.17g, %d) = %s, want %s", v, n, b, want);
}

static void dec(int n, int e, const char *want)
{
	char b[40];
	fmt_dec(b, n, e);
	CHECK(!strcmp(b, want), "fmt_dec(%d, %d) = %s, want %s", n, e, b, want);
}

static void numbers(void)
{
	sig(0, 9, "0"); sig(1, 9, "1"); sig(-1.5, 9, "-1.5"); sig(100, 9, "100"); sig(0.1, 9, "0.1");
	sig(3.4641016151377544, 9, "3.46410162"); sig(0.99999999999, 9, "1"); sig(999999999.9, 9, "1e9");
	sig(123456789, 9, "123456789"); sig(-0.00012345, 9, "-0.00012345"); sig(1.5e-7, 9, "1.5e-7");
	sig(2.5e30, 9, "2.5e30"); sig(NAN, 9, "undef"); sig(INFINITY, 9, "undef"); sig(1000, 9, "1000");
	sig(120, 2, "1.2e2"); sig(1e-5, 9, "1e-5"); sig(10.25, 9, "10.25"); sig(1e8, 9, "100000000");
	dec(5, -1, "0.5"); dec(-2, 0, "-2"); dec(500001, -5, "5.00001"); dec(15, 2, "1500"); dec(0, 3, "0");
	dec(3, -1, "0.3"); dec(12, 3, "12000"); dec(125, -2, "1.25"); dec(20, 4, "2e5"); dec(-25, 4, "-2.5e5");
	dec(10, -1, "1"); dec(100, 0, "100"); dec(-5, -3, "-0.005"); dec(3, -6, "3e-6"); dec(15, -7, "1.5e-6");
	dec(-1234, -3, "-1.234"); dec(1, 7, "1e7");
	char b[20];
	static const struct { int n, d; const char *w; } p[] = {{1,2,"pi/2"}, {-6,4,"-3pi/2"}, {4,2,"2pi"}, {0,2,"0"}, {-2,2,"-pi"}};
	for (int i = 0; i < 5; i++) {
		fmt_pi(b, p[i].n, p[i].d);
		CHECK(!strcmp(b, p[i].w), "fmt_pi %s, want %s", b, p[i].w);
	}
}

static void views(void)
{
	/* Zooming in anywhere must stop at the limit, with distinct x in neighbouring columns and a
	   tick spacing that advances (drawing the grid used to hang) */
	for (int pan = 0; pan < 60; pan++) {
		view_t v, w;
		view_standard(&v);
		for (int i = 0; i < pan; i++)
			view_pan(&v, 0.1, 0.03);
		int n = 0;
		for (; n < 1000; n++) {
			w = v;
			view_scale(&w, (w.xmin + w.xmax) / 2, (w.ymin + w.ymax) / 2, 1 / 1.5, 1 / 1.5);
			if (!view_valid(&w))
				break;
			v = w;
		}
		CHECK(n < 100, "zoom never stops");
		int m, e, den;
		double st = view_xtick(&v, &m, &e, &den), d = (v.xmax - v.xmin) / PLOT_W;
		CHECK(v.xmax + st != v.xmax && (v.xmax - v.xmin) / st < 20, "ticks");
		CHECK((float)(v.xmax - d) != (float)v.xmax, "columns merge at pan %d", pan);
	}
	view_t v;
	view_standard(&v);
	for (int i = 0; i < 200; i++) {
		view_t w = v;
		view_scale(&w, 0, 0, 1.5, 1.5);
		if (!view_valid(&w))
			break;
		v = w;
	}
	CHECK(v.xmax < 1e8, "zoom out never stops");
	v.xmin = v.xmax = 3;
	CHECK(!view_valid(&v), "empty window");
	view_standard(&v);
	CHECK(near(view_trace_step(&v), 0.1, 1e-12), "trace step %g", view_trace_step(&v));
	view_trig(&v);
	int m, e, den;
	view_xtick(&v, &m, &e, &den);
	CHECK(m == 1 && den == 2, "pi ticks %d/%d", m, den);
	CHECK(near(view_trace_step(&v), PI / 96, 1e-12) || near(view_trace_step(&v), PI / 48, 1e-12), "pi step");

	float y[PLOT_W];
	for (int i = 0; i < PLOT_W; i++)
		y[i] = 1 / ((i + 0.5f) / 20 - 10);
	view_fit_y(&v, y, PLOT_W);
	CHECK(v.ymax < 6 && v.ymin > -6, "fit 1/x: %g %g", v.ymin, v.ymax);
	for (int i = 0; i < PLOT_W; i++)
		y[i] = 7;
	view_fit_y(&v, y, PLOT_W);
	CHECK(v.ymin < 7 && v.ymax > 7 && view_valid(&v), "fit constant: %g %g", v.ymin, v.ymax);
	for (int i = 0; i < PLOT_W; i++)
		y[i] = i * i;
	view_fit_y(&v, y, PLOT_W);
	CHECK(v.ymin < 0 && v.ymax > 395 * 395, "fit x^2: %g %g", v.ymin, v.ymax);
}

int main(void)
{
	jets();
	find();
	areas();
	numbers();
	views();
	double c;
	CHECK(expr_const(comp(0, "2pi/3"), &c) && near(c, 2 * PI / 3, 1e-15), "constant");
	CHECK(!expr_const(comp(0, "2x"), &c), "2x is not constant");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
