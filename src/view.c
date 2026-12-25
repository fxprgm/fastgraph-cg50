#include "view.h"
#include "num.h"
#include <math.h>
#include <stdlib.h>

int plot_w = PLOT_W;

#define PI 3.14159265358979323846

void view_square(view_t *v)
{
	double c = (v->ymin + v->ymax) / 2, h = (v->xmax - v->xmin) * PLOT_H / plot_w;
	v->ymin = c - h / 2;
	v->ymax = c + h / 2;
}

void view_square_out(view_t *v)
{
	double w = v->xmax - v->xmin, h = v->ymax - v->ymin, c = (v->xmin + v->xmax) / 2;
	if (h * plot_w > w * PLOT_H) {
		w = h * plot_w / PLOT_H;
		v->xmin = c - w / 2;
		v->xmax = c + w / 2;
	}
	else
		view_square(v);
}

void view_standard(view_t *v)
{
	*v = (view_t){.xmin = -10, .xmax = 10};
	view_square(v);
}

void view_trig(view_t *v)
{
	*v = (view_t){.xmin = -2 * PI, .xmax = 2 * PI, .pi = true};
	view_square(v);
}

void view_scale(view_t *v, double x, double y, double fx, double fy)
{
	v->xmin = x + (v->xmin - x) * fx;
	v->xmax = x + (v->xmax - x) * fx;
	v->ymin = y + (v->ymin - y) * fy;
	v->ymax = y + (v->ymax - y) * fy;
}

void view_pan(view_t *v, double fx, double fy)
{
	double dx = (v->xmax - v->xmin) * fx, dy = (v->ymax - v->ymin) * fy;
	v->xmin += dx;
	v->xmax += dx;
	v->ymin += dy;
	v->ymax += dy;
}

static bool range_valid(double a, double b)
{
	double w = b - a, m = fmax(fabs(a), fabs(b));
	return isfinite(a) && isfinite(b) && w >= 1e-6 && w <= 1e8 && w >= m * 1e-4;
}

bool view_valid(const view_t *v)
{
	return range_valid(v->xmin, v->xmax) && range_valid(v->ymin, v->ymax);
}

double view_trace_step(const view_t *v)
{
	double px = (v->xmax - v->xmin) / plot_w;
	if (v->pi) {
		for (int d = 192; d >= 3; d /= 2)
			if (PI / d >= px)
				/* ... but when zoomed far in, pi/192 is a coarse step */
				return d == 192 && PI / d > 4 * px ? nice_step(px) : PI / d;
	}
	return nice_step(px);
}

double view_xtick(const view_t *v, int *m, int *e, int *den)
{
	double raw = (v->xmax - v->xmin) * 44 / plot_w;
	*den = 0;
	if (v->pi) {
		static const signed char steps[][2] = {
			{1, 12}, {1, 6}, {1, 4}, {1, 2}, {1, 1}, {2, 1}, {5, 1}, {10, 1}, {20, 1}, {50, 1},
		};
		if (raw > PI / 48)
			for (unsigned i = 0; i < sizeof steps / sizeof *steps; i++)
				if (PI * steps[i][0] / steps[i][1] >= raw) {
					*m = steps[i][0];
					*den = steps[i][1];
					return PI * *m / *den;
				}
	}
	return nice_tick(raw, m, e);
}

static int cmp(const void *a, const void *b)
{
	float x = *(const float *)a, y = *(const float *)b;
	return (x > y) - (x < y);
}

bool view_fit_y(view_t *v, float *ys, int n)
{
	if (!n)
		return false;
	qsort(ys, n, sizeof *ys, cmp);
	double lo = ys[0], hi = ys[n - 1];
	double a = ys[n / 20], b = ys[n - 1 - n / 20];
	if (b > a && hi - lo > 10 * (b - a)) {
		lo = fmax(lo, a - (b - a) / 4);
		hi = fmin(hi, b + (b - a) / 4);
	}
	double h = hi - lo, m = fmax(fabs(lo), fabs(hi));
	double margin = h > m * 1e-3 && h > 1e-5 ? h * 0.05 : m > 1e-3 ? m / 2 : 1;
	v->ymin = lo - margin;
	v->ymax = hi + margin;
	return true;
}
