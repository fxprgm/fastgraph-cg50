// Host test of the statistics: regressions, one-variable statistics, histogram bins, sorting:
// cc -O1 -o /tmp/test_stat tools/test_stat.c -lm && /tmp/test_stat
//
// The values expected were computed elsewhere: polynomials, and what is linear after taking
// logarithms, by solving the normal equations exactly in rational numbers (Python's fractions); the
// sine by Gauss-Newton steps in extended precision (NumPy). The logistic data are NIST's Rat42, with
// their certified parameters.
#include "../src/ff.c"
#include "../src/expr.c"
#undef fail
#include "../src/num.c"
#define fail eqn_fail
#define solve stat_solve
#include "../src/stat.c"
#undef fail

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static void put(int l, int n, const double *x)
{
	list_len[l] = n;
	memcpy(lists[l], x, n * sizeof *x);
}

#define PUT(l, ...) do { const double q[] = {__VA_ARGS__}; put(l, sizeof q / sizeof *q, q); } while (0)

/* The stored equation against the fit, in both precisions, across the data */
static void check_text(const char *what, const reg_t *g)
{
	double lo = 1e300, hi = -1e300, ylo = 1e300, yhi = -1e300, exact, drawn;
	int n = stat_collect(0, 1, -1, NULL);
	for (int i = 0; i < n; i++) {
		lo = fmin(lo, sx[i]);
		hi = fmax(hi, sx[i]);
		ylo = fmin(ylo, sy[i]);
		yhi = fmax(yhi, sy[i]);
	}
	text_error(g, g->text, lo, hi, &exact, &drawn);
	CHECK(exact <= 1e-5 * (yhi - ylo) && drawn <= 1.5e-3 * (yhi - ylo), "%s %s: %s is off by %g, drawn %g of %g", what,
		reg_names[g->model], g->text, exact, drawn, yhi - ylo);
}

static void fit(const char *what, reg_model_t m, double r2, int n, const double *c)
{
	reg_t g;
	stat_regress(&g, m, 0, 1, -1);
	CHECK(!g.err, "%s %s: %s", what, reg_names[m], g.err);
	if (g.err)
		return;
	for (int i = 0; i < n; i++)
		CHECK(fabs(g.c[i] - c[i]) <= 2e-9 * fabs(c[i]), "%s %s: %c = %.12g, want %.12g", what, reg_names[m], 'a' + i, g.c[i], c[i]);
	CHECK(fabs(g.r2 - r2) < 1e-11, "%s %s: r2 = %.12g, want %.12g", what, reg_names[m], g.r2, r2);
	CHECK(isnan(g.r) || fabs(g.r * g.r - g.r2) < 1e-12, "%s: r", what);
	printf("  %-6s %-12s %s\n", what, reg_names[m], g.text);
	check_text(what, &g);
}

#define FIT(what, m, r2, ...) do { const double q[] = {__VA_ARGS__}; fit(what, m, r2, sizeof q / sizeof *q, q); } while (0)

static void regressions(void)
{
	PUT(0, 0, 2, 5, 8, 11, 15, 18, 22, 25, 30);
	PUT(1, 62.8, 59.2, 54.9, 49.6, 46.1, 40.7, 38.2, 34.1, 31.9, 27.3);
	FIT("cool", REG_LINEAR, 0.983120945549, -1.17918473547, 60.5169124024);
	FIT("cool", REG_QUADRATIC, 0.99893257238, 0.0177726125928, -1.69472922877, 62.6017493006);
	FIT("cool", REG_CUBIC, 0.999338957473, -0.000348787318544, 0.0334093252086, -1.87104878752, 62.9133421028);
	FIT("cool", REG_QUARTIC, 0.999521524051, -3.17966831272e-05, 0.00155850811642, -0.00214247151946, -1.66063534995, 62.7318347792);
	FIT("cool", REG_EXP, 0.998961014729, 62.4615434241, 0.972899983565);

	/* large x: the equation has to be written around the middle */
	PUT(0, 2000, 2003, 2006, 2009, 2012, 2015, 2018, 2021);
	PUT(1, 142.3, 149.9, 158.0, 167.3, 177.9, 187.2, 196.0, 203.4);
	FIT("year", REG_LINEAR, 0.998153800633, 3.00158730159, -5861.94126984);
	FIT("year", REG_QUADRATIC, 0.998184575275, 0.00277777777778, -8.16785714286, 5366.01150794);
	FIT("year", REG_CUBIC, 0.999873183862, -0.00364758698092, 22.0031986532, -44239.7103656, 29647464.4081);
	FIT("year", REG_QUARTIC, 0.9998881049, -6.5469509914e-05, 0.522858211747, -1565.79913019, 2083924.48247, -1040005837.15);
	FIT("year", REG_LOG, 0.998134808732, -45727.1108008, 6034.58571071);
	FIT("year", REG_POWER, 0.996711905847, 9.20381985046e-115, 35.1982135332);
	FIT("year", REG_EXP, 0.996586576502, 8.88649061315e-14, 1.01766036514);

	PUT(0, 0.4, 0.7, 1, 1.5, 5.2, 9.5);
	PUT(1, 0.24, 0.6, 1, 1.9, 11.9, 29.5);
	FIT("power", REG_POWER, 0.999768426578, 0.998059472983, 1.50917418605);
	FIT("power", REG_LOG, 0.80755569679, 3.17382969294, 8.605920321);
	FIT("power", REG_EXP, 0.881725856691, 0.500545418529, 1.61018447634);
	FIT("power", REG_QUARTIC, 0.999999338394, 0.0043590512487, -0.0807953611943, 0.650025499322, 0.489704890715, -0.0498216816434);

	PUT(0, 0, 1.5, 3, 4.5, 6, 7.5, 9, 10.5, 12, 13.5, 15, 16.5, 18);
	PUT(1, 3.1, 4.4, 4.9, 4.2, 2.9, 1.6, 1.1, 1.8, 3.0, 4.5, 5.0, 4.1, 2.8);
	FIT("tide", REG_SINE, 0.997205078074, 1.89828168955725, 0.526796978426419, 0.0437107802297380, 2.99356777315561);

	PUT(0, 9, 14, 21, 28, 42, 57, 63, 70, 79);
	PUT(1, 8.93, 10.8, 18.59, 22.33, 39.35, 56.11, 61.73, 64.62, 67.08);
	FIT("rat42", REG_LOGISTIC, 0.99826669253, exp(2.6180768402), 6.7359200066e-02, 7.2462237576e+01);
}

/* Data made from a known curve give it back, whatever the scale */
static void exact(void)
{
	static const struct { reg_model_t m; double x0, dx; int n; double c[5]; } t[] = {
		{REG_LINEAR, -3, 1, 7, {2, 0}}, {REG_LINEAR, 1e5, 1, 5, {-0.5, 7}}, {REG_QUADRATIC, -4, 1, 9, {1, 0, -3}},
		{REG_CUBIC, -2, 0.5, 9, {1, 0, 0, 0}}, {REG_QUARTIC, 0, 1, 6, {-1, 0, 2, 0, 5}}, {REG_LOG, 1, 2, 8, {3, -2}},
		{REG_EXP, 0, 1, 6, {5, 2}}, {REG_EXP, 0, 1000, 6, {1e-3, 1.001}}, {REG_POWER, 1, 1, 6, {2, -1.5}},
		{REG_SINE, 0, 0.5, 20, {3, 1.7, -2, 10}}, {REG_SINE, 0, 0.1, 100, {3, 25, 1, -4}}, {REG_SINE, 2000, 1, 50, {0.01, 0.55, 1, 0.5}},
		{REG_SINE, 0, 1, 12, {8, 0.523598775598, -2.1, 15}}, {REG_LOGISTIC, 0, 1, 12, {20, 0.9, 100}},
		{REG_LOGISTIC, -5, 1, 12, {0.5, -0.7, 3e6}}, {REG_LOGISTIC, 0, 5, 200, {1000, 0.02, 1}},
	};
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
		const double *c = t[i].c;
		reg_t g;
		list_len[0] = list_len[1] = t[i].n;
		for (int k = 0; k < t[i].n; k++) {
			double x = lists[0][k] = t[i].x0 + k * t[i].dx, y = 0;
			switch (t[i].m) {
			case REG_LOG: y = c[0] + c[1] * log(x); break;
			case REG_EXP: y = c[0] * pow(c[1], x); break;
			case REG_POWER: y = c[0] * pow(x, c[1]); break;
			case REG_SINE: y = c[0] * sin(c[1] * x + c[2]) + c[3]; break;
			case REG_LOGISTIC: y = c[2] / (1 + c[0] * exp(-c[1] * x)); break;
			default:
				for (int j = 0; j <= (int)t[i].m + 1; j++)
					y = y * x + c[j];
			}
			lists[1][k] = y;
		}
		stat_regress(&g, t[i].m, 0, 1, -1);
		CHECK(!g.err, "exact %d %s: %s", i, reg_names[t[i].m], g.err);
		if (g.err)
			continue;
		for (int k = 0; k < g.ncoef; k++) {
			double tol = t[i].m == REG_SINE && k == 2 && t[i].x0 > 0 ? 1e-6 : 1e-8 * (1 + fabs(c[k]));
			CHECK(fabs(g.c[k] - c[k]) <= tol || (t[i].m == REG_SINE && k == 2 && fabs(fabs(g.c[k] - c[k]) - TWO_PI) < tol),
				"exact %d %s: %c = %.12g, want %.12g", i, reg_names[t[i].m], 'a' + k, g.c[k], c[k]);
			CHECK(c[k] != 0 || !strcmp(g.ctext[k], "0"), "exact %d %s: %c = %s, not 0", i, reg_names[t[i].m], 'a' + k, g.ctext[k]);
		}
		CHECK(g.r2 > 1 - 1e-9, "exact %d: r2 %.12g", i, g.r2);
		printf("  exact  %-12s %s\n", reg_names[t[i].m], g.text);
		check_text("exact", &g);
	}
}

static void errors(void)
{
	reg_t g;
	PUT(0, 1, 1, 1);
	PUT(1, 1, 2, 3);
	stat_regress(&g, REG_LINEAR, 0, 1, -1);
	CHECK(g.err, "a vertical line");
	PUT(0, 1, 2, 3, 4);
	PUT(1, 0, 2, 3, 4);
	stat_regress(&g, REG_EXP, 0, 1, -1);
	CHECK(g.err, "exp of 0");
	stat_regress(&g, REG_QUARTIC, 0, 1, -1);
	CHECK(g.err, "quartic through 4");
	stat_regress(&g, REG_CUBIC, 0, 1, -1);
	CHECK(!g.err && g.r2 > 1 - 1e-12, "cubic through 4");
	PUT(1, 5, 5, 5, 5);
	for (int m = 0; m < REGS; m++) {
		stat_regress(&g, m, 0, 1, -1);
		CHECK(g.err || isnan(g.r2), "%s of a constant: r2", reg_names[m]);
		if (!g.err)
			CHECK(fabs(reg_value(&g, 2.5) - 5) < 1e-12 && fabs(ff_float(0)) == 0, "%s of a constant: %s", reg_names[m], g.text);
	}
	/* growth without a limit isn't logistic */
	PUT(0, 0, 1, 2, 3, 4, 5, 6);
	PUT(1, 1, 2, 4, 8, 16, 32, 64);
	stat_regress(&g, REG_LOGISTIC, 0, 1, -1);
	CHECK(g.err, "logistic of 2^x: %s", g.text);
	/* missing values and frequencies */
	PUT(0, 1, 2, NAN, 4, 5, 6);
	PUT(1, 2, 4, 6, 8, 11);
	stat_regress(&g, REG_LINEAR, 0, 1, -1);
	CHECK(!g.err && g.n == 4 && g.skipped == 2, "missing: %d %d", g.n, g.skipped);
	PUT(0, 1, 2, 3, 4, 5);
	PUT(1, 2.1, 3.9, 6.2, 7.8, 10.1);
	PUT(2, 3, 1, 2, 5, 1);
	stat_regress(&g, REG_LINEAR, 0, 1, 2);
	CHECK(fabs(g.c[0] - 1.94090909090909) < 1e-9 && fabs(g.c[1] - 0.152272727272727) < 1e-9 && fabs(g.r2 - 0.997044340363) < 1e-11,
		"frequencies: %.12g %.12g %.12g", g.c[0], g.c[1], g.r2);
	lists[2][1] = -1;
	stat_regress(&g, REG_LINEAR, 0, 1, 2);
	CHECK(g.err, "a negative frequency");
	list_len[0] = list_len[1] = 0;
	for (int m = 0; m < REGS; m++) {
		stat_regress(&g, m, 0, 1, -1);
		CHECK(g.err && !g.n, "no data");
	}
}

static bool near(double a, double b)
{
	return (isnan(a) && isnan(b)) || fabs(a - b) <= 1e-11 * (1 + fabs(b));
}

static void one(const char *what, int lf, double n, double mean, double s, double sigma, double min, double q1,
	double med, double q3, double max, double lo, double hi)
{
	onevar_t o;
	int p;
	const char *err = stat_onevar(&o, 0, lf, &p);
	CHECK(!err && near(o.n, n) && near(o.mean, mean) && near(o.s, s) && near(o.sigma, sigma), "%s: %g %.12g %.12g %.12g", what, o.n, o.mean, o.s, o.sigma);
	CHECK(near(o.min, min) && near(o.q1, q1) && near(o.med, med) && near(o.q3, q3) && near(o.max, max) && near(o.lo, lo) && near(o.hi, hi),
		"%s: %g %g %g %g %g, %g %g", what, o.min, o.q1, o.med, o.q3, o.max, o.lo, o.hi);
}

static void one_variable(void)
{
	/* TI's and Casio's quartiles: the halves leave out the middle value */
	PUT(0, 7, 1, 3, 2, 6, 4, 5);
	one("1..7", -1, 7, 4, 2.16024689946928729, 2, 1, 2, 4, 6, 7, 1, 7);
	PUT(0, 4, 1, 3, 2, 6, 5);
	one("1..6", -1, 6, 3.5, 1.87082869338697069, 1.70782512765993306, 1, 2, 3.5, 5, 6, 1, 6);
	PUT(0, 12);
	one("one", -1, 1, 12, NAN, 0, 12, 12, 12, 12, 12, 12, 12);
	PUT(0, 1, 2, 3, 4, 5);
	PUT(1, 3, 1, 2, 5, 1);
	one("freq", 1, 12, 3, 1.41421356237309505, 1.35400640077266007, 1, 1.5, 3.5, 4, 5, 1, 5);
	PUT(0, 2, 3, 3, 4, 5, 5, 6, 30);
	one("outlier", -1, 8, 7.25, 9.28516481890794, 8.68547638302010, 2, 3, 4.5, 5.5, 30, 2, 6);
}

static void histogram(void)
{
	bins_t b;
	PUT(0, 1, 2, 2, 3, 5, 8, 9.99, 10);
	CHECK(stat_bins(&b, 0, -1, 0, 5) && b.start == 0 && b.n == 3 && b.count[0] == 4 && b.count[1] == 3 && b.count[2] == 1 && b.most == 4,
		"bins of 5: %d from %g", b.n, b.start);
	CHECK(stat_bins(&b, 0, -1, -100, 5) && b.start == 0 && b.n == 3, "bins from -100: %g", b.start);
	CHECK(stat_bins(&b, 0, -1, 6, 5) && b.start == 1 && b.n == 2 && b.count[0] == 5, "bins from 6: %g %d", b.start, b.n);
	CHECK(!stat_bins(&b, 0, -1, 0, 0.01), "too many bins");
	CHECK(stat_bins(&b, 0, -1, 0, 0) && b.width == 2 && b.start == 0, "automatic: %g from %g", b.width, b.start);
	PUT(0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7);
	CHECK(stat_bins(&b, 0, -1, 0, 0.1) && b.n == 7 && b.most == 1, "bins of 0.1: %d, %g", b.n, b.most);
	PUT(0, 4, 4, 4);
	CHECK(stat_bins(&b, 0, -1, 0, 0) && b.n == 1 && b.count[0] == 3, "equal values");
	list_len[0] = 0;
	CHECK(!stat_bins(&b, 0, -1, 0, 0), "no values");
}

static void sorting(void)
{
	PUT(0, 3, 1, NAN, 2);
	PUT(1, 30, 10, 99, 20);
	PUT(2, 7, 8);
	stat_sort(0, false);
	CHECK(lists[0][0] == 1 && lists[1][0] == 10 && lists[1][2] == 30 && lists[1][3] == 99 && lists[2][0] == 7, "sorting");
	stat_sort(0, true);
	CHECK(lists[0][0] == 3 && lists[1][0] == 30 && lists[1][3] == 99, "sorting down");
}

/* Random data: no crash, and an equation that agrees with the fit */
static void fuzz(int count)
{
	unsigned seed = 1;
	int fits = 0, off = 0, by[REGS] = {0};
	for (int t = 0; t < count; t++) {
#define RND (seed = seed * 1103515245 + 12345, (seed >> 16 & 0x7fff) / 32768.0)
		int n = 1 + (int)(RND * 25);
		double sx0 = pow(10, floor(RND * 9) - 4), sy0 = pow(10, floor(RND * 9) - 4), x0 = RND < 0.5 ? 0 : sx0 * floor(RND * 1000), y0 = RND < 0.5 ? 0 : RND * 100;
		list_len[0] = list_len[1] = n;
		for (int i = 0; i < n; i++) {
			lists[0][i] = x0 + sx0 * (RND < 0.5 ? i : RND * 10);
			lists[1][i] = y0 + sy0 * (RND * 10 - 2);
		}
		for (int m = 0; m < REGS; m++) {
			reg_t g;
			stat_regress(&g, m, 0, 1, -1);
			if (g.err)
				continue;
			fits++;
			double ylo = 1e300, yhi = -1e300, lo = 1e300, hi = -1e300, e, d;
			for (int i = 0; i < n; i++) {
				ylo = fmin(ylo, lists[1][i]);
				yhi = fmax(yhi, lists[1][i]);
				lo = fmin(lo, lists[0][i]);
				hi = fmax(hi, lists[0][i]);
			}
			CHECK(g.r2 >= 0 && g.r2 <= 1, "random %d %s: r2 %g", t, reg_names[m], g.r2);
			/* less than single precision can show */
			if (yhi - ylo < 0.01 * fmax(fabs(ylo), fabs(yhi)))
				continue;
			text_error(&g, g.text, lo, hi, &e, &d);
			if (!(e < 1e-3 * (yhi - ylo)) || !(d < 5e-3 * (yhi - ylo))) {
				by[m]++;
				if (off++ < 12)
					printf("  random %d %s: %s off by %g, drawn %g of %g; x %g to %g\n", t, reg_names[m], g.text, e, d, yhi - ylo, lo, hi);
			}
		}
	}
	printf("random: %d fits, %d equations off\n", fits, off);
	for (int m = 0; m < REGS; m++)
		if (by[m])
			printf("  %s: %d\n", reg_names[m], by[m]);
	CHECK(off <= fits / 200, "too many equations off");
}

int main(void)
{
	regressions();
	exact();
	errors();
	one_variable();
	histogram();
	sorting();
	fuzz(3000);
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
