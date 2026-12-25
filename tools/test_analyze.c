// Host test of derivatives, points of interest, areas, number formats and window limits:
// cc -O1 -o /tmp/test_analyze tools/test_analyze.c -lm && /tmp/test_analyze
#include "../src/ff.c"
#include "../src/expr.c"
#include "../src/num.c"
#include "../src/view.c"
#undef PI
#include "../src/analyze.c"
#undef fail
#define scan eqn_scan
#define fail eqn_fail
#include "../src/eqn.c"
#undef fail
#include <stdio.h>

static int fails;
#define PI 3.14159265358979323846
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static expr_t E[6];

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
	an_curve_t c[2] = {{comp(0, f), 0}, {g ? comp(1, g) : NULL, 0}};
	for (int dir = 1; dir >= -1; dir -= 2) {
		an_reset(c, 2, lo, hi);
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

	an_curve_t c[1] = {{comp(0, "3sin(x)"), 0}};
	double x = 0;
	an_reset(c, 1, -10, 10);
	CHECK(an_nearest(0, AN_ROOT, -1, 3, &x) && near(x, PI, 1e-13), "nearest right %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, 3.3, &x) && near(x, PI, 1e-13), "nearest left %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, x, &x) && near(x, PI, 1e-13), "nearest here %g", x);
	CHECK(an_nearest(0, AN_ROOT, -1, 0, &x) && x == 0, "nearest zero %g", x);
	CHECK(an_nearest(0, AN_EXTREMUM, -1, 1, &x) && an_is_max(0, x), "max");
	CHECK(an_nearest(0, AN_EXTREMUM, -1, -1, &x) && !an_is_max(0, x), "min");
	c[0].f = comp(0, "2-abs(x)");
	an_reset(c, 1, -10, 10);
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
		an_area_t s = an_area(&(an_curve_t){comp(0, t[i].f), 0},
			t[i].g ? &(an_curve_t){comp(1, t[i].g), 0} : NULL, t[i].a, t[i].b, 150, &a);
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

/* Sets the equations; NULL: unchanged */
static void setup(const char *const t[NEQ])
{
	for (int i = 0; i < NEQ; i++)
		strcpy(eqs[i].text, t[i] ? t[i] : "");
	eqs_compile();
	for (int i = 0; i < NEQ; i++)
		if (t[i])
			CHECK(eqs[i].ok, "%s: %s at %d", t[i], eqs[i].err, eqs[i].errpos);
}

static void value_is(int i, int member, double x, double want)
{
	double v[3];
	expr_member = member;
	expr_eval_jet(&eqs[i].code, x, 0, v);
	float s = ff_float(expr_eval(&eqs[i].code, ff_of(x)));
	CHECK(isnan(want) ? isnan(v[0]) : near(v[0], want, 1e-9), "%s [%d] at %g: %.12g, want %.12g", eqs[i].text, member, x, v[0], want);
	CHECK(isnan(want) ? !isfinite(s) : near(s, want, 2e-5), "%s [%d] at %g: single %g, want %.12g", eqs[i].text, member, x, s, want);
	expr_member = 0;
}

static void kinds(void)
{
	static const struct { const char *t; int kind; } k[] = {
		{"x^2-3", K_FUNCTION}, {"y=x^2-3", K_FUNCTION}, {" y = x|0<x<3", K_FUNCTION}, {"x^2|x>0|x<=3", K_FUNCTION},
		{"{1,2,3}x", K_FUNCTION}, {"r=2cos(3t)", K_POLAR}, {"r=t|0<t<6pi", K_POLAR}, {"r=2", K_POLAR},
		{"xy=cos(t),sin(t)", K_PARAMETRIC}, {"cos(t),sin(t)|0<=t<=a", K_PARAMETRIC}, {"xy={1,2}cos(t),sin(t)", K_PARAMETRIC},
		{"x^2+y^2=9", K_RELATION}, {"y<sin(x)", K_RELATION}, {"x=3", K_RELATION}, {"y=x+sin(y)", K_RELATION},
		{"y>=x|x>0", K_RELATION}, {"9>x^2+y^2", K_RELATION}, {"y'=x-y", K_SLOPES}, {"y'=-x/y|0,1", K_SLOPES}, {"y'=y|a,2", K_SLOPES},
	};
	static const char *wrong[] = {
		"x+t", "r=x", "r=2|0<t", "r=2|0<x<3", "xy=t", "x^2+y^2", "y", "{1,2", "{x,2}", "{1,2,3,4,5,6,7,8,9}", "x|3", "Y7", "Y1'''",
		"y'=x|0", "x=3=4", "x^2|x=3", "2,", "x<", "Y1(", "g(x)", "x|x<y", "xy=x,t",
	};
	memset(eqs, 0, sizeof eqs);
	for (unsigned i = 0; i < sizeof k / sizeof *k; i++) {
		strcpy(eqs[0].text, k[i].t);
		CHECK(eq_parse(&eqs[0]), "%s: %s at %d", k[i].t, eqs[0].err, eqs[0].errpos);
		CHECK((int)eqs[0].kind == k[i].kind, "%s: kind %d", k[i].t, eqs[0].kind);
	}
	for (unsigned i = 0; i < sizeof wrong / sizeof *wrong; i++) {
		strcpy(eqs[0].text, wrong[i]);
		CHECK(!eq_parse(&eqs[0]) && eqs[0].err, "%s: accepted", wrong[i]);
		CHECK(eqs[0].errpos >= 0 && eqs[0].errpos <= (int)strlen(wrong[i]), "%s: errpos %d", wrong[i], eqs[0].errpos);
	}
}

static void equations(void)
{
	const char *a[NEQ] = {"x^3", "Y1'", "Y1''(2x)+Y2", "a*sin(b*x)", "{1,a,3}x^2", "Y5'+Y4"};
	setup(a);
	expr_set_param(0, 2.5);
	expr_set_param(1, 3);
	value_is(1, 0, 2, 12);
	value_is(2, 0, 2, 6 * 4 + 12);
	value_is(3, 0, 0.4, 2.5 * sin(1.2));
	value_is(4, 0, 2, 4); value_is(4, 1, 2, 10); value_is(4, 2, 2, 12);
	value_is(5, 2, 2, 12 + 2.5 * sin(6));
	CHECK(eqs[5].members == 3 && eqs[5].params == 3, "closure: %d members, params %x", eqs[5].members, eqs[5].params);
	/* derivatives of derivatives, with an inner function: Y3 = 12x + 3x^2 */
	double v[3];
	expr_eval_jet(&eqs[2].code, 1.5, 2, v);
	CHECK(near(v[1], 12 + 6 * 1.5, 1e-10), "Y3' = %g", v[1]);

	const char *b[NEQ] = {"sin(x)/x", "Y1'", "Y2'", "Y3''", "x|0<x<3", "x^2|x>=1|x<2"};
	setup(b);
	double x = 1.3, s = sin(x), c = cos(x);
	value_is(1, 0, x, c / x - s / (x * x));
	value_is(2, 0, x, -s / x - 2 * c / (x * x) + 2 * s / (x * x * x));
	/* sin(x)/x, 4th derivative */
	value_is(3, 0, x, s / x + 4 * c / pow(x, 2) - 12 * s / pow(x, 3) - 24 * c / pow(x, 4) + 24 * s / pow(x, 5));
	value_is(4, 0, 1, 1); value_is(4, 0, 0, NAN); value_is(4, 0, 3, NAN); value_is(4, 0, -1, NAN);
	value_is(5, 0, 1, 1); value_is(5, 0, 2, NAN); value_is(5, 0, 0.5, NAN);

	const char *t[NEQ] = {"r=2|0<t<a", "xy=3cos(t),2sin(t)", "x^2+y^2=9", "y'=x-y|0,b", "x^2|x>Y6(1)", "a"};
	setup(t);
	double lo, hi, X[3], Y[3];
	CHECK(eq_range(&eqs[0], &lo, &hi) && lo == 0 && hi == 2.5, "range %g %g", lo, hi);
	CHECK(eq_range(&eqs[1], &lo, &hi) && near(hi, 2 * PI, 1e-15), "default range");
	CHECK(eq_start(&eqs[3], &lo, &hi) && lo == 0 && hi == 3, "start %g %g", lo, hi);
	eq_point(&eqs[1], 1, 1, X, Y);
	CHECK(near(X[0], 3 * cos(1), 1e-14) && near(Y[1], 2 * cos(1), 1e-14), "parametric point");
	eq_point(&eqs[0], 1, 1, X, Y);
	CHECK(near(Y[0], 2 * sin(1), 1e-14) && near(X[1], -2 * sin(1), 1e-14), "polar point");
	ff fx, fy;
	CHECK(eq_point_ff(&eqs[0], ff_of(1), &fx, &fy) && near(ff_float(fy), 2 * sin(1), 1e-6), "polar point, single");
	expr_set_y(2);
	value_is(2, 0, 1, 1 + 4 - 9);
	value_is(4, 0, 3, 9); value_is(4, 0, 2, NAN);

	/* cycles and wrong references */
	strcpy(eqs[0].text, "Y2"); strcpy(eqs[1].text, "Y1+1"); strcpy(eqs[2].text, "Y3"); strcpy(eqs[3].text, "r=t");
	strcpy(eqs[4].text, "Y4+x"); strcpy(eqs[5].text, "x");
	eqs_compile();
	for (int i = 0; i < 3; i++)
		CHECK(!eqs[i].ok && !strcmp(eqs[i].err, "refers to itself"), "cycle in Y%d", i + 1);
	CHECK(eqs[3].ok && !eqs[4].ok && eqs[5].ok, "reference to a polar curve");
	CHECK(!expr_refs[0] && expr_refs[5], "refs");

	/* analysis of a family member, and of a derivative */
	const char *m[NEQ] = {"x^2-{1,4,9}", "x^4", "Y2''-12"};
	setup(m);
	an_curve_t cv[4] = {{&eqs[0].code, 0}, {&eqs[0].code, 1}, {&eqs[0].code, 2}, {&eqs[2].code, 0}};
	an_reset(cv, 4, -10, 10);
	CHECK(an_nearest(1, AN_ROOT, -1, 1, &x) && near(x, 2, 1e-13), "root of member 1: %g", x);
	CHECK(an_nearest(2, AN_ROOT, -1, 1, &x) && near(x, 3, 1e-13), "root of member 2: %g", x);
	CHECK(an_nearest(3, AN_ROOT, -1, 2, &x) && near(x, 1, 1e-13), "root of a derivative: %g", x);
	CHECK(an_nearest(3, AN_EXTREMUM, -1, 2, &x) && x == 0, "extremum of a second derivative: %g", x);
}

/* Random equations: whatever is typed must not crash, and what compiles must evaluate alike in both
   precisions (run it with -fsanitize=address,undefined too) */
static void fuzz(int count)
{
	static const char *const part[] = {
		"x", "x", "x", "y", "t", "1", "2", "0.5", "3", "a", "b", "k", "+", "-", "*", "/", "^", "^2", "(", "(", ")", ")", ")",
		"sin(", "cos(", "tan(", "asin(", "atan(", "sqrt(", "ln(", "exp(", "abs(", "floor(", "tanh(", "sinh(", "{", "}", ",", "|", "<", ">", "=", "<=",
		"Y1", "Y2", "Y3", "'", "Y4(", "r=", "xy=", "y=", "y'=", "pi", "e", "{1,2,3}", "|0<x<3", " ", "|0<t<6pi",
	};
	unsigned seed = 1;
	int good = 0, differ = 0, values = 0;
	for (int n = 0; n < count; n++) {
		for (int i = 0; i < NEQ; i++) {
			if (i != n % NEQ && n)
				continue;
			char *s = eqs[i].text;
			s[0] = 0;
			seed = seed * 1103515245 + 12345;
			for (int k = 1 + (seed >> 16) % 14; k > 0; k--) {
				seed = seed * 1103515245 + 12345;
				const char *w = part[(seed >> 16) % (sizeof part / sizeof *part)];
				if (strlen(s) + strlen(w) <= TEXT_MAX)
					strcat(s, w);
			}
		}
		eqs_compile();
		for (int i = 0; i < NEQ; i++) {
			equation_t *e = &eqs[i];
			CHECK(e->ok || !e->text[0] || (e->err && e->errpos >= 0 && e->errpos <= (int)strlen(e->text)), "%s: no error", e->text);
			if (!e->ok)
				continue;
			good++;
			double x[3], y[3], lo, hi;
			ff fx, fy;
			eq_range(e, &lo, &hi);
			eq_start(e, &lo, &hi);
			for (expr_member = 0; expr_member < e->members; expr_member++) {
				expr_set_y(0.7);
				eq_point(e, 1.3, 1, x, y);
				bool ok = eq_point_ff(e, ff_of(1.3f), &fx, &fy);
				if (e->kind == K_FUNCTION && ok && isfinite(y[0]) && fabs(y[0]) < 1e6) {
					values++;
					differ += fabs(ff_float(fy) - y[0]) > 1e-3 * (1 + fabs(y[0]));
				}
			}
			expr_member = 0;
		}
	}
	printf("fuzz: %d compiled, %d values, %d differ\n", good, values, differ);
	/* ill-conditioned ones differ, such as tan near a pole */
	CHECK(good > count / 10 && differ < values / 100, "fuzz");
}

int main(void)
{
	jets();
	find();
	areas();
	numbers();
	views();
	kinds();
	equations();
	fuzz(100000);
	double c;
	CHECK(expr_const(comp(0, "2pi/3"), &c) && near(c, 2 * PI / 3, 1e-15), "constant");
	CHECK(!expr_const(comp(0, "2x"), &c), "2x is not constant");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
