#include "statplot.h"
#include "num.h"
#include "plot.h"
#include "stat.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

splot_t splots[NPLOTS];

const char *const splot_names[P_TYPES] = {
	"Scatter", "Line", "Histogram", "Box plot", "Box, outliers",
};

bool splot_xy(const splot_t *p)
{
	return p->type == P_SCATTER || p->type == P_LINE;
}

static bool is_box(const splot_t *p)
{
	return p->type == P_BOX || p->type == P_BOX_OUTLIERS;
}

/* The points of a plot into sx, sy, sw */
static int collect(const splot_t *p)
{
	int n = splot_xy(p) ? stat_collect(p->lx, p->ly, -1, NULL) : stat_collect(p->lx, -1, p->lf, NULL);
	return n < 0 ? 0 : n;
}

bool splot_shown(const splot_t *p)
{
	return p->on && collect(p);
}

bool splots_any(void)
{
	for (int i = 0; i < NPLOTS; i++)
		if (splot_shown(&splots[i]))
			return true;
	return false;
}

bool splots_no_y(void)
{
	bool any = false;
	for (int i = 0; i < NEQ; i++)
		if (eqs[i].on && eqs[i].ok)
			return false;
	for (int i = 0; i < NPLOTS; i++)
		if (splots[i].on) {
			if (!is_box(&splots[i]))
				return false;
			any |= splot_shown(&splots[i]);
		}
	return any;
}

void splot_label(char *buf, int i)
{
	const splot_t *p = &splots[i];
	if (splot_xy(p))
		sprintf(buf, "P%d L%d,L%d", i + 1, p->lx + 1, p->ly + 1);
	else
		sprintf(buf, "P%d L%d", i + 1, p->lx + 1);
}

/* Halfway to white */
static uint16_t lighter(uint16_t c)
{
	return ((c & 0xf7de) >> 1) + 0x7bef;
}

static void mark(int x, int y, int shape, uint16_t color)
{
	if (x < -4 || y < -4 || x > plot_w + 4 || y > PLOT_H + 4)
		return;
	switch (shape) {
	case 0:         /* a dot */
		clip_rect(x - 1, y - 3, x + 1, y + 3, color);
		clip_rect(x - 2, y - 2, x + 2, y + 2, color);
		clip_rect(x - 3, y - 1, x + 3, y + 1, color);
		break;
	case 1:         /* a square */
		clip_rect(x - 3, y - 3, x + 3, y + 3, color);
		clip_rect(x - 1, y - 1, x + 1, y + 1, C_WHITE);
		break;
	default:        /* a cross */
		clip_rect(x - 3, y, x + 3, y, color);
		clip_rect(x, y - 3, x, y + 3, color);
	}
}

/* A line between two points, which may be far outside: cut at a frame around the window, so that
   its slope stays right */
static void segment(const view_t *v, double x1, double y1, double x2, double y2, uint16_t color)
{
	double w = v->xmax - v->xmin, h = v->ymax - v->ymin, a = 0, b = 1;
	double from[4] = {x1 - (v->xmin - w / 8), v->xmax + w / 8 - x1, y1 - (v->ymin - h / 8), v->ymax + h / 8 - y1};
	double go[4] = {x1 - x2, x2 - x1, y1 - y2, y2 - y1};    /* outwards */
	for (int i = 0; i < 4; i++) {
		if (go[i] == 0) {
			if (from[i] < 0)
				return;
		}
		else if (go[i] > 0)
			b = fmin(b, from[i] / go[i]);
		else
			a = fmax(a, from[i] / go[i]);
	}
	if (a <= b)
		plot_line(px_of(v, x1 + a * (x2 - x1)), py_of(v, y1 + a * (y2 - y1)),
			px_of(v, x1 + b * (x2 - x1)), py_of(v, y1 + b * (y2 - y1)), 2, color);
}

static void draw_points(const view_t *v, int i)
{
	const splot_t *p = &splots[i];
	uint16_t color = palette[p->color];
	int n = collect(p);
	if (p->type == P_LINE)
		for (int k = 1; k < n; k++)
			segment(v, sx[k - 1], sy[k - 1], sx[k], sy[k], color);
	for (int k = 0; k < n; k++)
		mark(px_of(v, sx[k]), py_of(v, sy[k]), i, color);
}

static void draw_histogram(const view_t *v, const splot_t *p)
{
	static bins_t b;
	uint16_t color = palette[p->color], fill = lighter(lighter(color));
	if (!stat_bins(&b, p->lx, p->lf, p->start, p->width))
		return;
	int y0 = py_of(v, 0);
	for (int k = 0; k < b.n; k++) {
		if (!b.count[k])
			continue;
		int x1 = px_of(v, b.start + k * b.width), x2 = px_of(v, b.start + (k + 1) * b.width), y = py_of(v, b.count[k]);
		clip_rect(x1, y, x2, y0, fill);
		clip_rect(x1, y, x2, y, color);
		clip_rect(x1, y, x1, y0, color);
		clip_rect(x2, y, x2, y0, color);
	}
}

/* The box plots are one above the other; the row of pixels in the middle of plot i */
static int box_row(int i)
{
	int n = 0, k = 0;
	for (int j = 0; j < NPLOTS; j++)
		if (is_box(&splots[j]) && splot_shown(&splots[j])) {
			k += j < i;
			n++;
		}
	return PLOT_H * (2 * k + 1) / (2 * (n ? n : 1));
}

static void draw_box(const view_t *v, int i)
{
	enum { H = 14 };
	const splot_t *p = &splots[i];
	uint16_t color = palette[p->color];
	int y = box_row(i), n;
	onevar_t o;
	if (stat_onevar(&o, p->lx, p->lf, &n) || isnan(o.med))
		return;
	bool outliers = p->type == P_BOX_OUTLIERS;
	int a = px_of(v, outliers ? o.lo : o.min), b = px_of(v, o.q1), m = px_of(v, o.med), c = px_of(v, o.q3),
		d = px_of(v, outliers ? o.hi : o.max);
	clip_rect(a, y, b, y + 1, color);
	clip_rect(c, y, d, y + 1, color);
	clip_rect(a, y - 6, a + 1, y + 7, color);
	clip_rect(d - 1, y - 6, d, y + 7, color);
	clip_rect(b, y - H, c, y + H, color);
	clip_rect(b + 2, y - H + 2, c - 2, y + H - 2, lighter(lighter(color)));
	clip_rect(m - 1, y - H, m + 1, y + H, color);
	if (outliers)
		for (int k = 0; k < n; k++)
			if (sx[k] < o.lo || sx[k] > o.hi)
				mark(px_of(v, sx[k]), y, 0, color);
}

void splots_draw(const view_t *v, bool histograms)
{
	for (int i = 0; i < NPLOTS; i++) {
		const splot_t *p = &splots[i];
		if (!p->on || (p->type == P_HISTOGRAM) != histograms)
			continue;
		if (histograms)
			draw_histogram(v, p);
		else if (is_box(p))
			draw_box(v, i);
		else
			draw_points(v, i);
	}
}

bool splots_fit(view_t *v, int legend)
{
	double xlo = INFINITY, xhi = -INFINITY, ylo = INFINITY, yhi = -INFINITY;
	for (int i = 0; i < NPLOTS; i++) {
		const splot_t *p = &splots[i];
		static bins_t b;
		if (!p->on)
			continue;
		int n = collect(p);
		if (p->type == P_HISTOGRAM && stat_bins(&b, p->lx, p->lf, p->start, p->width)) {
			xlo = fmin(xlo, b.start);
			xhi = fmax(xhi, b.start + b.n * b.width);
			ylo = fmin(ylo, 0);
			yhi = fmax(yhi, b.most);
		}
		else
			for (int k = 0; k < n; k++) {
				xlo = fmin(xlo, sx[k]);
				xhi = fmax(xhi, sx[k]);
				if (splot_xy(p)) {
					ylo = fmin(ylo, sy[k]);
					yhi = fmax(yhi, sy[k]);
				}
			}
	}
	if (!(xlo <= xhi))
		return false;
	/* a single value gets a window around it */
	double w = xhi - xlo, h = yhi - ylo;
	if (w <= fabs(xhi) * 1e-3)
		w = fmax(fabs(xhi) * 0.1, 1e-3);
	v->xmin = (xlo + xhi - w) / 2 - w * 0.06;
	v->xmax = (xlo + xhi + w) / 2 + w * 0.06;
	v->pi = false;
	if (ylo <= yhi) {
		if (h <= fabs(yhi) * 1e-3)
			h = fmax(fabs(yhi) * 0.1, 1e-3);
		/* pixels to leave free: for the legend, and below for labels */
		int above = legend ? 16 + 16 * (legend > 4 ? 4 : legend) : 12, below = 20;
		double unit = h / (PLOT_H - above - below), mid = (ylo + yhi) / 2;
		v->ymin = mid - h / 2 - below * unit;
		v->ymax = mid + h / 2 + above * unit;
	}
	else if (splots_no_y()) {
		/* the x axis at the bottom, with its labels */
		v->ymin = -20.0 / (PLOT_H - 20);
		v->ymax = 1;
	}
	return true;
}

/* ---- Trace ---- */

int splot_stops(const splot_t *p)
{
	static bins_t b;
	onevar_t o;
	int n;
	if (splot_xy(p))
		return collect(p);
	if (p->type == P_HISTOGRAM)
		return stat_bins(&b, p->lx, p->lf, p->start, p->width) ? b.n : 0;
	if (stat_onevar(&o, p->lx, p->lf, &n) || isnan(o.med))
		return 0;
	int stops = 5;
	if (p->type == P_BOX_OUTLIERS)
		for (int k = 0; k < n; k++)
			stops += sx[k] < o.lo || sx[k] > o.hi;
	return stops;
}

void splot_stop(int i, int k, stop_t *s)
{
	const splot_t *p = &splots[i];
	char a[24], b[24];
	int n;
	memset(s, 0, sizeof *s);
	s->py = -1;
	if (splot_xy(p)) {
		n = collect(p);
		if (k >= n)
			return;
		s->x = sx[k];
		s->y = sy[k];
		sprintf(s->left, "P%d %d/%d", i + 1, k + 1, n);
		fmt_sig(a, s->x, 9);
		fmt_sig(b, s->y, 9);
		sprintf(s->right, "x=%s y=%s", a, b);
	}
	else if (p->type == P_HISTOGRAM) {
		static bins_t h;
		if (!stat_bins(&h, p->lx, p->lf, p->start, p->width) || k >= h.n)
			return;
		s->x = h.start + (k + 0.5) * h.width;
		s->y = h.count[k];
		fmt_sig(a, h.start + k * h.width, 6);
		fmt_sig(b, h.start + (k + 1) * h.width, 6);
		sprintf(s->left, "P%d", i + 1);
		sprintf(s->right, "%s <= x < %s  n=", a, b);
		fmt_sig(s->right + strlen(s->right), s->y, 6);
	}
	else {
		static const char *const names[] = {"Minimum", "Q1", "Median", "Q3", "Maximum"};
		onevar_t o;
		if (stat_onevar(&o, p->lx, p->lf, &n))
			return;
		/* from left to right: outliers, the five values, outliers */
		int low = 0, m;
		bool outliers = p->type == P_BOX_OUTLIERS;
		while (outliers && sx[low] < o.lo)
			low++;
		m = k - low;
		const double five[] = {outliers ? o.lo : o.min, o.q1, o.med, o.q3, outliers ? o.hi : o.max};
		if (m < 0)
			s->x = sx[k];
		else if (m < 5)
			s->x = five[m];
		else {
			int j = 0;
			while (j < n && sx[j] <= o.hi)
				j++;
			j += m - 5;
			s->x = sx[j < n ? j : n - 1];
		}
		s->py = box_row(i);
		/* a whisker that stops before an outlier doesn't end at the minimum */
		const char *name = m < 0 || m > 4 ? "Outlier" : (m == 0 && five[0] > o.min) || (m == 4 && five[4] < o.max) ? "Whisker" : names[m];
		sprintf(s->left, "P%d %s", i + 1, name);
		fmt_sig(a, s->x, 9);
		sprintf(s->right, "x=%s", a);
	}
}
