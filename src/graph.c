// The graph: grid, axes and curves (render), and on top of them the trace cursor, its readout and
// the areas (overlay), which can be redrawn without the curves.

#include "app.h"
#include "analyze.h"
#include "input.h"
#include "num.h"
#include "prof.h"
#include "ff.h"
#include <gint/keyboard.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_GRID    C_RGB(27, 27, 28)
#define C_AXIS    C_RGB(8, 8, 10)
#define C_LABEL   C_RGB(12, 12, 14)

typedef struct {
	uint32_t plot_us;   /* grid, axes and curves into VRAM */
	uint32_t lcd_us;    /* VRAM to the display */
	uint32_t grid_us;   /* background, grid, axes and labels */
	uint32_t eq_us[NEQ];/* each curve */
	int points;         /* expression evaluations */
} timing_t;

static struct {
	bool grid, legend, time;
} show = {true, true, true};

static void clip_rect(int x1, int y1, int x2, int y2, int color)
{
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 >= SCREEN_W) x2 = SCREEN_W - 1;
	if (y2 >= PLOT_H) y2 = PLOT_H - 1;
	if (x1 <= x2 && y1 <= y2)
		drect(x1, y1, x2, y2, color);
}

static int px_of(const view_t *v, double x)
{
	double p = (x - v->xmin) * PLOT_W / (v->xmax - v->xmin);
	return p < -1000 ? -1000 : p > 2000 ? 2000 : (int)floor(p + 0.5);
}

static int py_of(const view_t *v, double y)
{
	double p = (v->ymax - y) * PLOT_H / (v->ymax - v->ymin);
	return p < -1000 ? -1000 : p > 2000 ? 2000 : (int)floor(p + 0.5);
}

static void grid_and_axes(const view_t *v)
{
	int mx, ex, den, my, ey;
	double stx = view_xtick(v, &mx, &ex, &den);
	double sty = nice_tick((v->ymax - v->ymin) * 34 / PLOT_H, &my, &ey);
	int ax = px_of(v, 0), ay = py_of(v, 0);
	/* Ticks are counted: adding the step to x would stop advancing in a tiny window */
	int kx0 = (int)ceil(v->xmin / stx), kx1 = (int)floor(v->xmax / stx);
	int ky0 = (int)ceil(v->ymin / sty), ky1 = (int)floor(v->ymax / sty);
	/* Pixel positions of the ticks: the first exactly, the others from it in single precision
	   (+0.5: rounded when converted) */
	float px0 = (kx0 * stx - v->xmin) * PLOT_W / (v->xmax - v->xmin) + 0.5;
	float py0 = (v->ymax - ky0 * sty) * PLOT_H / (v->ymax - v->ymin) + 0.5;
	float dpx = stx * PLOT_W / (v->xmax - v->xmin), dpy = sty * PLOT_H / (v->ymax - v->ymin);

	if (show.grid) {
		for (int k = kx0; k <= kx1; k++) {
			int px = (int)(px0 + (k - kx0) * dpx);
			clip_rect(px, 0, px, PLOT_H - 1, C_GRID);
		}
		for (int k = ky0; k <= ky1; k++) {
			int py = (int)(py0 - (k - ky0) * dpy);
			clip_rect(0, py, SCREEN_W - 1, py, C_GRID);
		}
	}
	clip_rect(ax, 0, ax, PLOT_H - 1, C_AXIS);
	clip_rect(0, ay, SCREEN_W - 1, ay, C_AXIS);

	/* labels in gint's small font, along the axes (or the edges when an axis is off screen) */
	font_t const *old = dfont(NULL);
	char buf[32];
	int ly = ay < 0 ? 2 : ay > PLOT_H - 12 ? PLOT_H - 12 : ay + 3;
	for (int k = kx0; k <= kx1; k++) {
		if (!k)
			continue;
		int px = (int)(px0 + (k - kx0) * dpx);
		clip_rect(px, ay - 2, px, ay + 2, C_AXIS);
		if (den)
			fmt_pi(buf, k * mx, den);
		else
			fmt_dec(buf, k * mx, ex);
		/* the labels at the edges are moved inside */
		int w, h;
		dsize(buf, NULL, &w, &h);
		px = px < w / 2 + 1 ? w / 2 + 1 : px > SCREEN_W - w / 2 - 2 ? SCREEN_W - w / 2 - 2 : px;
		dtext_opt(px, ly, C_LABEL, C_NONE, DTEXT_CENTER, DTEXT_TOP, buf, -1);
	}
	int lx = ax < 0 ? 3 : ax > SCREEN_W - 40 ? SCREEN_W - 3 : ax + 4;
	int halign = ax > SCREEN_W - 40 ? DTEXT_RIGHT : DTEXT_LEFT;
	for (int k = ky0; k <= ky1; k++) {
		int py = (int)(py0 - (k - ky0) * dpy);
		if (!k || py < 6 || py > PLOT_H - 6)
			continue;
		clip_rect(ax - 2, py, ax + 2, py, C_AXIS);
		fmt_dec(buf, k * my, ey);
		dtext_opt(lx, py, C_LABEL, C_NONE, halign, DTEXT_MIDDLE, buf, -1);
	}
	dfont(old);
}

/* A vertical span y1..y2 at column x, drawn with a square brush covering [x-lo, x+hi] and
   [y-lo, y+hi], straight into VRAM and clipped to the plot */
static inline void span(uint16_t *vram, int x, int y1, int y2, int lo, int hi, uint16_t color)
{
	int xa = x - lo, xb = x + hi;
	int ya = (y1 < y2 ? y1 : y2) - lo, yb = (y1 < y2 ? y2 : y1) + hi;
	if (xa < 0) xa = 0;
	if (xb >= SCREEN_W) xb = SCREEN_W - 1;
	if (ya < 0) ya = 0;
	if (yb >= PLOT_H) yb = PLOT_H - 1;
	for (int y = ya; y <= yb; y++) {
		uint16_t *p = vram + y * SCREEN_W;
		for (int c = xa; c <= xb; c++)
			p[c] = color;
	}
}

/* x of each pixel column's centre, shared by all curves of a frame */
static ff xs[SCREEN_W];

static void columns(const view_t *v)
{
	double dx = (v->xmax - v->xmin) / SCREEN_W;
	ff x0 = ff_of((float)(v->xmin + dx / 2)), d = ff_of((float)dx);
	for (int px = 0; px < SCREEN_W; px++)
		xs[px] = ff_add(x0, ff_mul(ff_from_int(px), d));
}

/* One curve, sampled once per pixel column. Consecutive samples are joined by vertical spans
   (half in each column), drawn with a square brush of the curve's width: for a function graph
   that is a correct thick line. */
static int curve(const view_t *v, const equation_t *e)
{
	ff ymax = ff_of((float)v->ymax), sy = ff_of((float)(PLOT_H / (v->ymax - v->ymin)));
	int lo = (e->width - 1) / 2, hi = e->width - 1 - lo;
	uint16_t color = palette[e->color];
	uint16_t *vram = gint_vram;
	bool have = false;
	int prev = 0;

	for (int px = 0; px < SCREEN_W; px++) {
		ff y = expr_eval(&e->code, xs[px]);
		if (!ff_finite(y)) {
			have = false;
			continue;
		}
		int py = ff_to_int_clamp(ff_mul(ff_sub(ymax, y), sy), -2 * PLOT_H, 3 * PLOT_H);
		/* A segment crossing the whole plot may be a pole (tan, 1/x) rather than a steep curve:
		   then the value halfway between the columns is not between the two ends. */
		bool jump = false;
		if (have && ((prev < 0 && py >= PLOT_H) || (py < 0 && prev >= PLOT_H))) {
			ff ym = expr_eval(&e->code, ff_mul(ff_add(xs[px - 1], xs[px]), ff_of(0.5f)));
			int pm = ff_finite(ym) ? ff_to_int_clamp(ff_mul(ff_sub(ymax, ym), sy), -4 * PLOT_H, 5 * PLOT_H) : -9 * PLOT_H;
			int a = prev < py ? prev : py, b = prev < py ? py : prev;
			jump = pm < a || pm > b;
		}
		if (have && !jump) {
			int mid = (prev + py) / 2;
			span(vram, px - 1, prev, mid, lo, hi, color);
			span(vram, px, mid, py, lo, hi, color);
		}
		else
			span(vram, px, py, py, lo, hi, color);
		prev = py;
		have = true;
	}
	return SCREEN_W;
}

static void legend(void)
{
	int y = 4;
	for (int i = 0; i < NEQ; i++) {
		equation_t *e = &eqs[i];
		if (!e->on || !e->ok)
			continue;
		char buf[TEXT_MAX + 8];
		sprintf(buf, "Y%d=%s", i + 1, e->text);
		int w, h;
		dsize(buf, NULL, &w, &h);
		drect(4, y - 1, 4 + 18 + w + 4, y + LINE_H - 2, C_WHITE);
		drect(6, y + 4, 18, y + 8, palette[e->color]);
		dtext(22, y, palette[e->color], buf);
		y += LINE_H;
	}
}

/* Everything above the F-key labels, except the overlay; returns its timing */
static void render(const view_t *v, timing_t *t)
{
	uint32_t t0 = prof_now();
	dclear(C_WHITE);
	grid_and_axes(v);
	columns(v);
	uint32_t t1 = prof_now();
	t->grid_us = prof_us(t0, t1);
	t->points = 0;
	for (int i = 0; i < NEQ; i++) {
		t->eq_us[i] = 0;
		if (!eqs[i].on || !eqs[i].ok)
			continue;
		t->points += curve(v, &eqs[i]);
		uint32_t t2 = prof_now();
		t->eq_us[i] = prof_us(t1, t2);
		t1 = t2;
	}
	if (show.legend)
		legend();
	t->plot_us = prof_us(t0, prof_now());
}

static void fmt_ms(char *buf, uint32_t us)
{
	sprintf(buf, "%d.%02d", (int)(us / 1000), (int)(us % 1000 / 10));
}

/* The time of the last redraw, in the top right corner */
static void draw_time(const timing_t *t)
{
	char p[16], l[16], buf[64];
	fmt_ms(p, t->plot_us);
	fmt_ms(l, t->lcd_us);
	uint32_t frame = t->plot_us + t->lcd_us;
	sprintf(buf, "plot %s ms  lcd %s ms  %d fps", p, l, frame ? (int)(1000000 / frame) : 0);
	font_t const *old = dfont(NULL);
	int w, h;
	dsize(buf, NULL, &w, &h);
	drect(SCREEN_W - w - 6, 0, SCREEN_W - 1, h + 3, C_WHITE);
	dtext_opt(SCREEN_W - 3, 2, C_LABEL, C_NONE, DTEXT_RIGHT, DTEXT_TOP, buf, -1);
	dfont(old);
}

/* Redraw many times and report the averages */
static void benchmark(const view_t *v)
{
	enum { N = 60, M = 30 };
	timing_t t;
	uint32_t sum = 0, best = 0xffffffff, grid = 0, eq[NEQ] = {0};
	int points = 0;
	for (int i = 0; i < N; i++) {
		render(v, &t);
		sum += t.plot_us;
		if (t.plot_us < best)
			best = t.plot_us;
		points = t.points;
		grid += t.grid_us;
		for (int k = 0; k < NEQ; k++)
			eq[k] += t.eq_us[k];
	}
	uint32_t t0 = prof_now();
	for (int i = 0; i < M; i++) {
		render(v, &t);
		dupdate();
	}
	uint32_t frame = prof_us(t0, prof_now()) / M;

	char avg[16], mn[16], fr[16];
	fmt_ms(avg, sum / N);
	fmt_ms(mn, best);
	fmt_ms(fr, frame);
	uint32_t evals = sum ? (uint64_t)points * N * 1000000 / sum : 0;

	int shown = 0;
	for (int k = 0; k < NEQ; k++)
		shown += eqs[k].on && eqs[k].ok;
	int x1 = 24, y1 = 12, x2 = SCREEN_W - 24, y2 = y1 + (8 + shown) * LINE_H + 12;
	drect_border(x1, y1, x2, y2, C_WHITE, 2, C_TITLE);
	int y = y1 + 6;
	dtext(x1 + 10, y, C_TITLE, "Benchmark");
	y += LINE_H + 4;
	dprint(x1 + 10, y, C_BLACK, "plot   avg %s ms, best %s", avg, mn);
	y += LINE_H;
	dprint(x1 + 10, y, C_BLACK, "frame  %s ms with LCD = %d fps", fr, frame ? (int)(1000000 / frame) : 0);
	y += LINE_H;
	dprint(x1 + 10, y, C_BLACK, "points %d per frame", points);
	y += LINE_H;
	dprint(x1 + 10, y, C_BLACK, "       %d evaluations/s", (int)evals);
	y += LINE_H;
	fmt_ms(avg, grid / N);
	dprint(x1 + 10, y, C_BLACK, "grid   %s ms", avg);
	y += LINE_H;
	for (int k = 0; k < NEQ; k++) {
		if (!eqs[k].on || !eqs[k].ok)
			continue;
		fmt_ms(avg, eq[k] / N);
		char name[24];
		snprintf(name, sizeof name, "%.15s", eqs[k].text);
		dprint(x1 + 10, y, palette[eqs[k].color], "Y%d     %s ms  %s", k + 1, avg, name);
		y += LINE_H;
	}
	y += 4;
	dtext(x1 + 10, y, C_LABEL, "any key: back");
	dupdate();
	getkey();
}

/* ---- Trace, points of interest and areas ---- */

enum { AREA_OFF, AREA_FROM, AREA_TO, AREA_DONE };

static struct {
	bool on;
	int cur;                /* the curve being traced */
	double x;
	char label[40];         /* what the point is: "Root", "Maximum" */
	bool slope;             /* also show dy/dx */
	int area;
	int other;              /* the area's second curve, or -1 for the x axis */
	double from, to;
} tr;

static char msg[50];            /* shown until the next key */
static uint16_t *snapshot;      /* the plot without the overlay, if there is memory for it */
static timing_t timing;

static const expr_t *shown(int i)
{
	return i >= 0 && eqs[i].on && eqs[i].ok ? &eqs[i].code : NULL;
}

static void restart_analysis(const view_t *v)
{
	const expr_t *c[AN_CURVES];
	for (int i = 0; i < NEQ; i++)
		c[i] = shown(i);
	an_reset(c, v->xmin, v->xmax);
}

/* A value read off a graph `span` wide or high; what is 0 but for rounding errors is shown as 0 */
static void fmt_coord(char *buf, double v, double span, int digits)
{
	fmt_sig(buf, fabs(v) < span * 1e-13 ? 0 : v, digits);
}

/* Turns trace on, on a curve that is shown; false if there is none */
static bool trace_on(const view_t *v)
{
	if (!shown(tr.cur)) {
		int i = 0;
		while (i < NEQ && !shown(i))
			i++;
		if (i == NEQ) {
			strcpy(msg, "No curve to trace");
			return false;
		}
		tr.cur = i;
	}
	if (!tr.on || !(tr.x >= v->xmin && tr.x <= v->xmax)) {
		double st = view_trace_step(v);
		tr.x = floor((v->xmin + v->xmax) / 2 / st + 0.5) * st;
		tr.label[0] = 0;
	}
	tr.on = true;
	return true;
}

static void trace_off(void)
{
	tr.on = false;
	tr.slope = false;
	tr.area = AREA_OFF;
	tr.label[0] = 0;
}

static void trace_curve(int dir)
{
	for (int n = 0; n < NEQ; n++) {
		tr.cur = (tr.cur + dir + NEQ) % NEQ;
		if (shown(tr.cur))
			break;
	}
	tr.label[0] = 0;
}

/* Hatches the area between the curve and the other one or the axis */
static void hatch(const view_t *v, double from, double to)
{
	const expr_t *f = shown(tr.cur), *g = shown(tr.other);
	uint16_t color = palette[eqs[tr.cur].color];
	ff ymax = ff_of((float)v->ymax), sy = ff_of((float)(PLOT_H / (v->ymax - v->ymin)));
	int a = px_of(v, fmin(from, to)), b = px_of(v, fmax(from, to));
	if (a < 0)
		a = 0;
	for (int x = a; x < b && x < SCREEN_W; x++) {
		ff p = expr_eval(f, xs[x]), q = g ? expr_eval(g, xs[x]) : 0;
		if (!ff_finite(p) || !ff_finite(q))
			continue;
		int y1 = ff_to_int_clamp(ff_mul(ff_sub(ymax, p), sy), 0, PLOT_H - 1);
		int y2 = ff_to_int_clamp(ff_mul(ff_sub(ymax, q), sy), 0, PLOT_H - 1);
		if (y1 > y2) {
			int t = y1;
			y1 = y2;
			y2 = t;
		}
		/* diagonal lines, 4 pixels apart */
		for (int y = y1 + ((0 - x - y1) & 3); y <= y2; y += 4)
			gint_vram[y * SCREEN_W + x] = color;
	}
}

static void dotted_column(int x, uint16_t color)
{
	if (x >= 0 && x < SCREEN_W)
		for (int y = 0; y < PLOT_H; y += 3)
			gint_vram[y * SCREEN_W + x] = color;
}

/* A line of the readout: the left part in the curve's colour */
static void readout(int y, const char *left, uint16_t color, const char *right)
{
	drect(0, y, SCREEN_W - 1, y + LINE_H - 1, C_SELECT);
	dtext(5, y + 2, color, left);
	dtext_opt(SCREEN_W - 5, y + 2, C_BLACK, C_NONE, DTEXT_RIGHT, DTEXT_TOP, right, -1);
}

static void overlay(const view_t *v)
{
	char a[32], b[32], left[60], right[80];
	int lines = msg[0] ? 1 : 0, py = 0;
	double j[3] = {0}, w = v->xmax - v->xmin, h = v->ymax - v->ymin;
	uint16_t color = palette[eqs[tr.cur].color];

	if (tr.on) {
		lines += 1 + tr.slope + (tr.area != AREA_OFF);
		if (tr.area >= AREA_TO) {
			double to = tr.area == AREA_TO ? tr.x : tr.to;
			hatch(v, tr.from, to);
			dotted_column(px_of(v, tr.from), C_BLACK);
			dotted_column(px_of(v, to), C_BLACK);
		}
		expr_eval_jet(shown(tr.cur), tr.x, tr.slope ? 1 : 0, j);
		int px = px_of(v, tr.x);
		if (!isfinite(j[0]))
			dotted_column(px, C_LABEL);
		else {
			/* a cross; at the edge when the point is above or below the window */
			py = py_of(v, j[0]);
			int cy = py < 0 ? 0 : py >= PLOT_H ? PLOT_H - 1 : py;
			clip_rect(px - 7, cy - 1, px + 7, cy + 1, C_WHITE);
			clip_rect(px - 1, cy - 7, px + 1, cy + 7, C_WHITE);
			clip_rect(px - 6, cy, px + 6, cy, C_BLACK);
			clip_rect(px, cy - 6, px, cy + 6, C_BLACK);
			clip_rect(px - 2, cy - 2, px + 2, cy + 2, C_BLACK);
			clip_rect(px - 1, cy - 1, px + 1, cy + 1, color);
		}
	}
	if (!lines)
		return;

	/* The readout is at the bottom, unless the cursor is there */
	int y = PLOT_H - lines * LINE_H;
	if (tr.on && isfinite(j[0]) && py >= y - 8)
		y = 0;
	if (msg[0]) {
		readout(y, msg, C_RED, "");
		y += LINE_H;
	}
	if (!tr.on)
		return;
	if (tr.area != AREA_OFF) {
		if (tr.area == AREA_FROM)
			readout(y, "Area from here?", C_BLACK, "arrows or number, EXE");
		else {
			double s, to = tr.area == AREA_TO ? tr.x : tr.to;
			an_area_t r = an_area(shown(tr.cur), shown(tr.other), tr.from, to,
				tr.area == AREA_TO ? 12 : 150, &s);
			fmt_sig(a, s, 9);
			/* while moving, a rough value is good enough */
			sprintf(right, "%s%s", r == AN_ROUGH ? "~" : "", r == AN_UNDEFINED ? "undef" : a);
			fmt_coord(a, tr.from, w, 5);
			fmt_coord(b, to, w, 5);
			sprintf(left, "Area %s to %s", a, b);
			readout(y, left, color, right);
		}
		y += LINE_H;
	}
	if (tr.slope) {
		fmt_sig(a, fabs(j[1]) * w < 1e-13 * h ? 0 : j[1], 9);
		sprintf(right, "dy/dx=%s", a);
		readout(y, "Slope", color, right);
		y += LINE_H;
	}
	fmt_coord(a, tr.x, w, 9);
	fmt_coord(b, j[0], h, 9);
	sprintf(left, "Y%d %s", tr.cur + 1, tr.label);
	sprintf(right, "x=%s y=%s", a, b);
	readout(y, left, color, right);
}

/* ---- The window ---- */

#define HISTORY 16
static view_t history[HISTORY];
static int nhistory;

/* Changes the window, if it can be drawn; zoom: keep the old one for Undo */
static bool set_view(view_t *v, const view_t *to, bool zoom)
{
	if (!view_valid(to)) {
		strcpy(msg, "Zoom limit");
		return false;
	}
	if (zoom) {
		if (nhistory == HISTORY)
			memmove(history, history + 1, --nhistory * sizeof *history);
		history[nhistory++] = *v;
	}
	*v = *to;
	return true;
}

/* Zooms around the trace cursor if it is on the screen, else around the centre */
static bool zoom(view_t *v, double fx, double fy)
{
	double x = (v->xmin + v->xmax) / 2, y = (v->ymin + v->ymax) / 2, j[3];
	if (tr.on && tr.x >= v->xmin && tr.x <= v->xmax) {
		x = tr.x;
		expr_eval_jet(shown(tr.cur), tr.x, 0, j);
		if (j[0] >= v->ymin && j[0] <= v->ymax)
			y = j[0];
	}
	view_t to = *v;
	view_scale(&to, x, y, fx, fy);
	return set_view(v, &to, true);
}

static bool pan(view_t *v, double fx, double fy)
{
	view_t to = *v;
	view_pan(&to, fx, fy);
	return set_view(v, &to, false);
}

/* Moves the window so that x is in it; whether it moved */
static bool show_x(view_t *v, double x)
{
	double w = v->xmax - v->xmin;
	if (x >= v->xmin && x <= v->xmax)
		return false;
	view_t to = *v;
	if (x < v->xmin - w || x > v->xmax + w)
		view_pan(&to, (x - (v->xmin + v->xmax) / 2) / w, 0);
	else
		while (x < to.xmin || x > to.xmax)
			view_pan(&to, x < to.xmin ? -0.25 : 0.25, 0);
	return set_view(v, &to, false);
}

static bool fit_y(view_t *v)
{
	static float ys[NEQ * PLOT_W];
	int n = 0;
	for (int i = 0; i < NEQ; i++)
		if (shown(i))
			for (int px = 0; px < PLOT_W; px++) {
				ff y = expr_eval(shown(i), xs[px]);
				if (ff_finite(y))
					ys[n++] = ff_float(y);
			}
	view_t to = *v;
	if (!view_fit_y(&to, ys, n)) {
		strcpy(msg, "Nothing to fit");
		return false;
	}
	return set_view(v, &to, true);
}

static void restore_plot(const view_t *v)
{
	if (snapshot)
		memcpy(gint_vram, snapshot, PLOT_W * PLOT_H * 2);
	else
		render(v, &timing);
}

/* Box zoom: a corner, then the opposite one */
static bool box_zoom(view_t *v)
{
	int x = PLOT_W / 2, y = PLOT_H / 2, x1 = -1, y1 = -1, held = 0;
	const char *what = "Box: first corner";
	if (tr.on) {
		double j[3];
		expr_eval_jet(shown(tr.cur), tr.x, 0, j);
		x = px_of(v, tr.x);
		if (j[0] >= v->ymin && j[0] <= v->ymax)
			y = py_of(v, j[0]);
	}
	for (;;) {
		restore_plot(v);
		if (x1 >= 0) {
			clip_rect(x < x1 ? x : x1, y, x < x1 ? x1 : x, y, C_BLACK);
			clip_rect(x < x1 ? x : x1, y1, x < x1 ? x1 : x, y1, C_BLACK);
			clip_rect(x, y < y1 ? y : y1, x, y < y1 ? y1 : y, C_BLACK);
			clip_rect(x1, y < y1 ? y : y1, x1, y < y1 ? y1 : y, C_BLACK);
		}
		clip_rect(x - 5, y, x + 5, y, C_RED);
		clip_rect(x, y - 5, x, y + 5, C_RED);
		readout(y > PLOT_H - 30 ? 0 : PLOT_H - LINE_H, what, C_BLACK, "arrows, EXE");
		dupdate();

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		held = ev.type == KEYEV_HOLD ? held + 1 : 0;
		int step = held > 6 ? 8 : held ? 4 : 1;
		switch (ev.key) {
		case KEY_LEFT:  x -= step; break;
		case KEY_RIGHT: x += step; break;
		case KEY_UP:    y -= step; break;
		case KEY_DOWN:  y += step; break;
		case KEY_EXIT:
			return false;
		case KEY_EXE:
			if (held)
				break;
			if (x1 < 0) {
				x1 = x;
				y1 = y;
				what = "Box: opposite corner";
			}
			else if (abs(x - x1) >= 4 && abs(y - y1) >= 4) {
				double sx = (v->xmax - v->xmin) / PLOT_W, sy = (v->ymax - v->ymin) / PLOT_H;
				view_t to = *v;
				to.xmin = v->xmin + (x < x1 ? x : x1) * sx;
				to.xmax = v->xmin + (x < x1 ? x1 : x) * sx;
				to.ymin = v->ymax - (y < y1 ? y1 : y) * sy;
				to.ymax = v->ymax - (y < y1 ? y : y1) * sy;
				return set_view(v, &to, true);
			}
			else
				what = "Box: too small";
			break;
		}
		x = x < 0 ? 0 : x >= PLOT_W ? PLOT_W - 1 : x;
		y = y < 0 ? 0 : y >= PLOT_H ? PLOT_H - 1 : y;
	}
}

/* The window's limits, typed */
static bool window_form(view_t *v)
{
	static const char *const names[4] = {"Xmin =", "Xmax =", "Ymin =", "Ymax ="};
	static const char *const keys[6] = {"", "", "", "", "", "DRAW"};
	double val[4] = {v->xmin, v->xmax, v->ymin, v->ymax};
	int sel = 0;
	const char *err = NULL;
	for (;;) {
		dclear(C_WHITE);
		drect(0, 0, SCREEN_W - 1, 19, C_TITLE);
		dtext(8, 4, C_WHITE, "Window");
		dtext_opt(SCREEN_W - 8, 4, C_RGB(20, 22, 28), C_NONE, DTEXT_RIGHT, DTEXT_TOP, "EXIT: cancel  F6: draw", -1);
		for (int i = 0; i < 4; i++) {
			char b[32];
			int y = 30 + i * 26;
			if (i == sel)
				drect(0, y, SCREEN_W - 1, y + 23, C_SELECT);
			fmt_sig(b, val[i], 9);
			dtext(28, y + 6, C_BLACK, names[i]);
			dtext(90, y + 6, C_BLACK, b);
		}
		dtext(28, 142, err ? C_RED : C_GREYTXT, err ? err : "Type a number, such as -2.5 or 3pi");
		fkey_bar(keys);
		dupdate();

		key_event_t ev = getkey_opt(GETKEY_DEFAULT, NULL);
		const char *t = key_text(ev, false);
		err = NULL;
		if (t || ev.key == KEY_EXE) {
			if (prompt(names[sel], t, &val[sel]) && sel < 3)
				sel++;
			continue;
		}
		switch (ev.key) {
		case KEY_UP:
			sel = (sel + 3) % 4;
			break;
		case KEY_DOWN:
			sel = (sel + 1) % 4;
			break;
		case KEY_EXIT:
			return false;
		case KEY_F6: {
			view_t to = {val[0], val[1], val[2], val[3], v->pi};
			if (!(val[0] < val[1] && val[2] < val[3]))
				err = "The minimum must be below the maximum";
			else if (!view_valid(&to))
				err = "Too small or too large to draw";
			else
				return set_view(v, &to, true);
			break;
		}
		}
	}
}

/* ---- Menus ---- */

static const char *const tabs[6] = {"TRACE", "ZOOM", "ANALYZE", "VIEW", "POINTS", "LIST"};

static int menu(int tab, const menu_item_t *items, int n)
{
	fkey_tab(tab, tabs[tab], true);
	return popup(tab, items, n);
}

/* These return whether the plot has to be drawn again */

static bool zoom_menu(view_t *v)
{
	enum { BOX, IN, OUT, FIT, SQUARE, TRIG, STANDARD, UNDO, WINDOW, XIN, XOUT, YIN, YOUT, N };
	static const menu_item_t items[N] = {
		{"Box", NULL, -1, 0}, {"In", "+", -1, 0}, {"Out", "-", -1, 0}, {"Fit y", NULL, -1, 0},
		{"Square", NULL, -1, 0}, {"Trig", NULL, -1, 0}, {"Standard", NULL, -1, 0},
		{"Undo", "DEL", -1, 0}, {"Window...", NULL, -1, 0},
		{"X in", "SHIFT >", -1, 0}, {"X out", "SHIFT <", -1, 0},
		{"Y in", "SHIFT ^", -1, 0}, {"Y out", "SHIFT v", -1, 0},
	};
	view_t to = *v;
	switch (menu(1, items, N)) {
	case BOX:    return box_zoom(v);
	case IN:     return zoom(v, 1 / 1.5, 1 / 1.5);
	case OUT:    return zoom(v, 1.5, 1.5);
	case FIT:    return fit_y(v);
	case SQUARE: view_square(&to); return set_view(v, &to, true);
	case TRIG:   view_trig(&to); return set_view(v, &to, true);
	case STANDARD: view_standard(&to); return set_view(v, &to, true);
	case UNDO:
		if (nhistory) {
			*v = history[--nhistory];
			return true;
		}
		strcpy(msg, "Nothing to undo");
		return false;
	case WINDOW:
		window_form(v);
		return true;    /* the form covered the plot */
	case XIN:    return zoom(v, 1 / 1.5, 1);
	case XOUT:   return zoom(v, 1.5, 1);
	case YIN:    return zoom(v, 1, 1 / 1.5);
	case YOUT:   return zoom(v, 1, 1.5);
	}
	return false;
}

/* The nearest intersection with any other curve */
static bool nearest_cross(double *x, int *other)
{
	bool found = false;
	for (int i = 0; i < NEQ; i++) {
		double p;
		if (i == tr.cur || !shown(i) || !an_nearest(tr.cur, AN_CROSS, i, tr.x, &p))
			continue;
		if (!found || fabs(p - tr.x) < fabs(*x - tr.x)) {
			*x = p;
			*other = i;
		}
		found = true;
	}
	return found;
}

static void start_area(const view_t *v)
{
	/* down to the axis, or to another curve if there are any */
	menu_item_t items[NEQ];
	int which[NEQ], n = 0;
	static const char *const names[NEQ] = {"Y1", "Y2", "Y3", "Y4", "Y5", "Y6"};
	items[n] = (menu_item_t){"to the x axis", NULL, -1, C_BLACK};
	which[n++] = -1;
	for (int i = 0; i < NEQ; i++)
		if (i != tr.cur && shown(i)) {
			items[n] = (menu_item_t){names[i], NULL, -1, palette[eqs[i].color]};
			which[n++] = i;
		}
	int k = 0;
	if (n > 1) {
		restore_plot(v);        /* over the first menu */
		overlay(v);
		k = menu(2, items, n);
	}
	if (k < 0)
		return;
	tr.other = which[k];
	tr.area = AREA_FROM;
}

static void analyze_menu(const view_t *v)
{
	enum { ROOT, EXTREMUM, CROSS, INFLECTION, SLOPE, AREA, N };
	const menu_item_t items[N] = {
		{"Root", NULL, -1, 0}, {"Min / max", NULL, -1, 0}, {"Intersection", NULL, -1, 0},
		{"Inflection", NULL, -1, 0}, {"Slope", NULL, tr.on && tr.slope, 0}, {"Area", NULL, -1, 0},
	};
	int k = menu(2, items, N), other = -1;
	if (k < 0 || !trace_on(v))
		return;
	double x = tr.x;
	bool found;
	switch (k) {
	case ROOT:
		if (!(found = an_nearest(tr.cur, AN_ROOT, -1, tr.x, &x)))
			strcpy(msg, "No root in the window");
		else
			strcpy(tr.label, "Root");
		break;
	case EXTREMUM:
		if (!(found = an_nearest(tr.cur, AN_EXTREMUM, -1, tr.x, &x)))
			strcpy(msg, "No minimum or maximum in the window");
		else
			strcpy(tr.label, an_is_max(tr.cur, x) ? "Maximum" : "Minimum");
		break;
	case INFLECTION:
		if (!(found = an_nearest(tr.cur, AN_INFLECTION, -1, tr.x, &x)))
			strcpy(msg, "No inflection in the window");
		else
			strcpy(tr.label, "Inflection");
		break;
	case CROSS:
		if (!(found = nearest_cross(&x, &other)))
			strcpy(msg, "No intersection in the window");
		else
			sprintf(tr.label, "meets Y%d", other + 1);
		break;
	case SLOPE:
		tr.slope = !tr.slope;
		return;
	case AREA:
		start_area(v);
		return;
	default:
		return;
	}
	if (found)
		tr.x = x;
}

static bool view_menu(const view_t *v)
{
	enum { GRID, LEGEND, TIME, BENCH, N };
	const menu_item_t items[N] = {
		{"Grid", NULL, show.grid, 0}, {"Legend", NULL, show.legend, 0},
		{"Redraw time", NULL, show.time, 0}, {"Benchmark", NULL, -1, 0},
	};
	switch (menu(3, items, N)) {
	case GRID:   show.grid = !show.grid; return true;
	case LEGEND: show.legend = !show.legend; return true;
	case TIME:   show.time = !show.time; return true;
	case BENCH:  benchmark(v); return true;
	}
	return false;
}

/* The next point of interest of the traced curve that is on the screen: a root, an extremum, an
   inflection or an intersection, whichever comes first */
static void next_point(const view_t *v, int dir)
{
	bool was_on = tr.on;
	if (!trace_on(v))
		return;
	/* from the window's edge if trace was off: the first press shows the first point */
	double x = was_on ? tr.x : dir > 0 ? v->xmin - an_eps() * 2 : v->xmax + an_eps() * 2;
	for (;;) {
		double best = dir * 1e30, p, at[3 + NEQ], j[3];
		for (int k = 0; k < 3 + NEQ; k++) {
			an_kind_t kind = k == 0 ? AN_ROOT : k == 1 ? AN_EXTREMUM : k == 2 ? AN_INFLECTION : AN_CROSS;
			int o = k - 3;
			at[k] = NAN;
			if (o >= 0 && (o == tr.cur || !shown(o)))
				continue;
			if (!an_next(tr.cur, kind, o, x, dir, best + dir * an_eps(), &p))
				continue;
			at[k] = p;
			if ((best - p) * dir > 0)
				best = p;
		}
		if (fabs(best) >= 1e30) {
			strcpy(msg, dir > 0 ? "No more points to the right" : "No more points to the left");
			return;
		}
		x = best;
		expr_eval_jet(shown(tr.cur), x, 0, j);
		if (!(j[0] >= v->ymin && j[0] <= v->ymax))
			continue;
		tr.x = x;
		/* it may be several things at once (sin at 0) */
		tr.label[0] = 0;
		for (int k = 0; k < 3 + NEQ && strlen(tr.label) < 12; k++) {
			char name[12];
			if (!(fabs(at[k] - best) <= an_eps()))
				continue;
			if (k < 3)
				strcpy(name, k == 0 ? "Root" : k == 2 ? "Infl." : an_is_max(tr.cur, x) ? "Max" : "Min");
			else
				sprintf(name, "=Y%d", k - 2);
			if (tr.label[0])
				strcat(tr.label, ",");
			strcat(tr.label, name);
		}
		return;
	}
}

void graph_screen(view_t *v)
{
	bool draw = true;
	int held = 0;
	if (!snapshot)
		snapshot = malloc(PLOT_W * PLOT_H * 2);
	nhistory = 0;
	msg[0] = 0;
	/* The equations may have been edited */
	if (tr.on && !shown(tr.cur))
		trace_off();
	if (tr.area != AREA_OFF && tr.other >= 0 && !shown(tr.other))
		tr.area = AREA_OFF;
	tr.label[0] = 0;

	for (;;) {
		if (draw) {
			render(v, &timing);
			restart_analysis(v);
			if (snapshot)
				memcpy(snapshot, gint_vram, PLOT_W * PLOT_H * 2);
		}
		else
			restore_plot(v);
		draw = false;
		if (show.time)
			draw_time(&timing);
		overlay(v);
		fkey_bar(tabs);
		if (tr.on)
			fkey_tab(0, tabs[0], true);
		uint32_t t0 = prof_now();
		dupdate();
		timing.lcd_us = prof_us(t0, prof_now());

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		bool hold = ev.type == KEYEV_HOLD;
		held = hold ? held + 1 : 0;
		msg[0] = 0;

		if (ev.shift && !hold) {
			switch (ev.key) {
			case KEY_RIGHT: draw = zoom(v, 1 / 1.5, 1); continue;
			case KEY_LEFT:  draw = zoom(v, 1.5, 1); continue;
			case KEY_UP:    draw = zoom(v, 1, 1 / 1.5); continue;
			case KEY_DOWN:  draw = zoom(v, 1, 1.5); continue;
			case KEY_F5:    next_point(v, -1); continue;
			}
		}
		if (ev.key == KEY_ADD || ev.key == KEY_SUB) {
			double f = ev.key == KEY_ADD ? 1 / 1.5 : 1.5;
			draw = zoom(v, f, f);
			continue;
		}
		if (tr.on) {
			/* Holding LEFT or RIGHT speeds up */
			int steps = held > 25 ? 6 : held > 8 ? 3 : 1;
			double st = view_trace_step(v);
			bool moved = true;
			switch (ev.key) {
			case KEY_LEFT:
				tr.x = (ceil(tr.x / st - 1e-6) - steps) * st;
				break;
			case KEY_RIGHT:
				tr.x = (floor(tr.x / st + 1e-6) + steps) * st;
				break;
			case KEY_UP:
			case KEY_DOWN:
				if (tr.area == AREA_OFF)
					trace_curve(ev.key == KEY_UP ? -1 : 1);
				continue;
			default:
				moved = false;
			}
			if (!moved && !hold) {
				const char *t = key_text(ev, false);
				double x;
				if (t) {
					if (!prompt("x =", t, &x))
						continue;
					if (fabs(x) > 1e8) {
						strcpy(msg, "Too far away");
						continue;
					}
					tr.x = x;
					moved = true;
				}
			}
			if (moved) {
				tr.label[0] = 0;
				draw = show_x(v, tr.x);
				if (tr.x < v->xmin || tr.x > v->xmax)   /* couldn't go there: zoom limit */
					tr.x = (v->xmin + v->xmax) / 2;
				continue;
			}
		}
		else {
			switch (ev.key) {
			case KEY_LEFT:  draw = pan(v, -0.1, 0); continue;
			case KEY_RIGHT: draw = pan(v, 0.1, 0); continue;
			case KEY_UP:    draw = pan(v, 0, 0.1); continue;
			case KEY_DOWN:  draw = pan(v, 0, -0.1); continue;
			}
		}
		if (hold)
			continue;
		switch (ev.key) {
		case KEY_F1:
			if (tr.on)
				trace_off();
			else
				trace_on(v);
			break;
		case KEY_F2: draw = zoom_menu(v); break;
		case KEY_F3: analyze_menu(v); break;
		case KEY_F4: draw = view_menu(v); break;
		case KEY_F5: next_point(v, 1); break;
		case KEY_DEL:
			if (nhistory) {
				*v = history[--nhistory];
				draw = true;
			}
			break;
		case KEY_EXE:
			if (tr.area == AREA_FROM) {
				tr.from = tr.x;
				tr.area = AREA_TO;
			}
			else if (tr.area == AREA_TO) {
				tr.to = tr.x;
				tr.area = AREA_DONE;
			}
			break;
		case KEY_EXIT:
			/* one step back: the area, the trace, the graph */
			if (tr.area != AREA_OFF)
				tr.area = AREA_OFF;
			else if (tr.on)
				trace_off();
			else
				return;
			break;
		case KEY_F6:
			return;
		}
	}
}
