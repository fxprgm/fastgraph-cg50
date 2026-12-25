// Tests of the smooth lines on a computer, against lines drawn with 16 x 16 points per pixel:
//   cc -O1 -o test_ink tools/test_ink.c -lm && ./test_ink
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t vram[396 * 224], *gint_vram = vram;
int plot_w = 396;
#include "../src/ink.c"

static double cover[PLOT_H][PLOT_W];

static double seg_dist(double px, double py, double x1, double y1, double x2, double y2)
{
	double dx = x2 - x1, dy = y2 - y1, l = dx * dx + dy * dy, t = l ? ((px - x1) * dx + (py - y1) * dy) / l : 0;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return hypot(px - x1 - t * dx, py - y1 - t * dy);
}

/* The coverage that ink.c aims at: by the distance from the whole line */
static double worst, total;
static int count, wx, wy;
static bool quiet;

static void compare(const char *name, const double *xs, const double *ys, const bool *join, int n, double w, double limit)
{
	worst = total = count = 0;
	for (int y = 0; y < PLOT_H; y++)
		for (int x = 0; x < plot_w; x++) {
			double d = 1e9;
			for (int i = 0; i < n; i++) {
				if ((n > 2 && fabs(xs[i] - x) > 6) || isnan(ys[i]))
					continue;
				double e = i && join[i] ? seg_dist(x, y, xs[i - 1], ys[i - 1], xs[i], ys[i]) : hypot(x - xs[i], y - ys[i]);
				d = e < d ? e : d;
			}
			double want = fmin(1, fmax(0, reach((int)w) / 32.0 - d)), got = mask[y][x] / 32.0, off = fabs(want - got);
			cover[y][x] = want;
			if (want > 0 || got > 0) {
				total += off;
				count++;
			}
			if (off > worst) {
				worst = off;
				wx = x;
				wy = y;
			}
		}
	if (!quiet || worst > limit)
		printf("%-34s width %g: mean error %.3f, worst %.2f at %d,%d%s\n", name, w, count ? total / count : 0, worst, wx, wy,
		worst > limit ? "  TOO MUCH" : "");
	if (worst > limit)
		exit(1);
	/* everything that was drawn is found and cleared by the flush */
	ink_flush(0);
	for (int y = 0; y < PLOT_H; y++)
		for (int x = 0; x < PLOT_W; x++)
			if (mask[y][x]) {
				printf("left over at %d,%d\n", x, y);
				exit(1);
			}
}

static double f(int k, double x)
{
	switch (k) {
	case 0: return 3 * sin(x);
	case 1: return x * x / 4 - 3;
	case 2: return 4 * cos(2 * x) * exp(-x * x / 30);
	case 3: return fabs(x) - 2;
	case 4: return sin(20 * x);
	case 5: return x < 1 ? NAN : sqrt(x - 1);
	case 6: return floor(x);
	case 7: return 8 * x + 1;
	case 8: return 4 * sin(5 * x);
	case 9: return x * x * x - 3 * x;
	default: return exp(x);
	}
}

int main(void)
{
	static const char *const names[] = {"3sin(x)", "x^2/4-3", "4cos(2x)exp(-x^2/30)", "abs(x)-2", "sin(20x)", "sqrt(x-1)",
		"floor(x)", "8x+1", "4sin(5x)", "x^3-3x", "exp(x)"};
	static double xs[PLOT_W], ys[PLOT_W];
	static int yi[PLOT_W];
	static bool join[PLOT_W];
	for (int k = 0; k < 11; k++)
		for (int w = 1; w <= 6; w++) {
			for (int i = 0; i < PLOT_W; i++) {
				double y = f(k, -10 + 20 * (i + 0.5) / PLOT_W);
				double p = isnan(y) ? NAN : (PLOT_H / 2.0 - y * PLOT_W / 20) - 0.5;
				p = p < -2 * PLOT_H ? -2 * PLOT_H : p > 3 * PLOT_H ? 3 * PLOT_H : p;
				xs[i] = i;
				yi[i] = isnan(p) ? INK_NONE : (int)floor(p * INK + 0.5);
				ys[i] = isnan(p) ? NAN : yi[i] / 32.0;
				join[i] = i && !isnan(ys[i]) && !isnan(ys[i - 1]);
			}
			ink_curve(yi, join, PLOT_W, w);
			compare(names[k], xs, ys, join, PLOT_W, w, 0.6);
		}
	ink_disc(50 * INK, 40 * INK, 6 * INK);
	compare("disc", (double[]){50}, (double[]){40}, (bool[]){false}, 1, 6, 0.1);
	srand(1);
	quiet = true;
	double sum = 0, most = 0;
	int lines = 0;
	for (int i = 0; i < 150; i++) {
		int span = i < 60 ? 300 : 16000;
		int x1 = rand() % 12672 - 100, y1 = rand() % 6592, x2 = x1 + rand() % (2 * span) - span, y2 = y1 + rand() % span - span / 2;
		int w = i % 6 + 1;
		double x[2] = {x1 / 32.0, x2 / 32.0}, y[2] = {y1 / 32.0, y2 / 32.0};
		bool j[2] = {false, true};
		ink_line(x1, y1, x2, y2, w, false);
		compare("line", x, y, j, 2, w, 0.2);
		sum += total / (count ? count : 1);
		most = worst > most ? worst : most;
		lines++;
	}
	printf("%d lines: mean error %.3f, worst %.2f\n", lines, sum / lines, most);
	return 0;
}
