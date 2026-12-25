// The graph screen: the plot (plot.c), and on top of it the trace cursor, its readout, areas,
// tangents and sliders (overlay), which can be redrawn without the curves; and its menus.

#include "app.h"
#include "analyze.h"
#include "input.h"
#include "num.h"
#include "plot.h"
#include "prof.h"
#include "statplot.h"
#include <gint/keyboard.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_LABEL   C_RGB(12, 12, 14)

static bool show_time = true;
static char msg[50];            /* shown until the next key */
static uint16_t *snapshot;      /* the plot without the overlay, if there is memory for it */
static timing_t timing;
static bool fine;               /* the plot shown is the fine one */
static bool split;              /* a table is beside the plot */

static void fmt_ms(char *buf, uint32_t us)
{
	sprintf(buf, "%d.%02d", (int)(us / 1000), (int)(us % 1000 / 10));
}

/* Redraw many times and report the averages */
static void benchmark(const view_t *v)
{
	timing_t t;
	uint32_t sum = 0, best = 0xffffffff, grid = 0, stat = 0, eq[NEQ] = {0};
	int points = 0;
	t.lcd_us = 0;
	/* about two seconds of it */
	plot_render(v, &t, true);
	int N = t.plot_us < 25000 ? 60 : t.plot_us > 300000 ? 5 : 1500000 / t.plot_us, M = N / 2 + 1;
	for (int i = 0; i < N; i++) {
		plot_render(v, &t, true);
		sum += t.plot_us;
		if (t.plot_us < best)
			best = t.plot_us;
		points = t.points;
		grid += t.grid_us;
		stat += t.stat_us;
		for (int k = 0; k < NEQ; k++)
			eq[k] += t.eq_us[k];
	}
	uint32_t t0 = prof_now();
	for (int i = 0; i < M; i++) {
		plot_render(v, &t, true);
		dupdate();
	}
	uint32_t frame = prof_us(t0, prof_now()) / M;

	char avg[16], mn[16], fr[16];
	fmt_ms(avg, sum / N);
	fmt_ms(mn, best);
	fmt_ms(fr, frame);
	uint32_t evals = sum ? (uint64_t)points * N * 1000000 / sum : 0;

	int shown = splots_any();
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
	if (splots_any()) {
		fmt_ms(avg, stat / N);
		dprint(x1 + 10, y, C_BLACK, "data   %s ms", avg);
		y += LINE_H;
	}
	y += 4;
	dtext(x1 + 10, y, C_LABEL, "any key: back");
	dupdate();
	getkey();
}

/* ---- The curves that can be traced ---- */

static struct {
	const equation_t *e;
	int eq, member;
} curves[AN_CURVES];
static int ncurves;

enum { AREA_OFF, AREA_FROM, AREA_TO, AREA_DONE };

static struct {
	bool on;
	int cur;                /* index into curves[] */
	double x;               /* x, or t */
	char label[40];         /* what the point is: "Root", "Maximum" */
	bool slope, tangent;
	int area;
	int other;              /* the area's second curve, or -1 for the x axis */
	double from, to;
} tr;

/* Trace on a statistics plot; then the other one is off */
static struct {
	bool on;
	int plot, k;            /* splots[], and which of its stops */
} dt;

static void list_curves(const view_t *v)
{
	int eq = ncurves ? curves[tr.cur].eq : 0, member = ncurves ? curves[tr.cur].member : 0;
	an_curve_t a[AN_CURVES];
	ncurves = 0;
	tr.cur = 0;
	for (int i = 0; i < NEQ; i++) {
		const equation_t *e = &eqs[i];
		if (!e->on || !e->ok || e->kind == K_RELATION || e->kind == K_SLOPES)
			continue;
		for (int m = 0; m < e->members; m++) {
			if (i == eq && m == member)
				tr.cur = ncurves;
			curves[ncurves].e = e;
			curves[ncurves].eq = i;
			curves[ncurves].member = m;
			a[ncurves++] = (an_curve_t){e->kind == K_FUNCTION ? &e->code : NULL, m};
		}
	}
	an_reset(a, ncurves, v->xmin, v->xmax);
}

static void curve_name(char *buf, int c)
{
	if (curves[c].e->members > 1)
		sprintf(buf, "Y%d.%d", curves[c].eq + 1, curves[c].member + 1);
	else
		sprintf(buf, "Y%d", curves[c].eq + 1);
}

static uint16_t curve_color(int c)
{
	return palette[curves[c].e->color];
}

static bool is_function(int c)
{
	return curves[c].e->kind == K_FUNCTION;
}

static an_curve_t an_curve(int c)
{
	return (an_curve_t){&curves[c].e->code, curves[c].member};
}

/* The point of curve c at x (or t), with derivatives for order 1 */
static void point(int c, double t, int order, double x[3], double y[3])
{
	expr_member = curves[c].member;
	eq_point(curves[c].e, t, order, x, y);
	expr_member = 0;
}

/* Where the trace cursor is, if it's on and in the window */
static bool cursor(const view_t *v, double *x, double *y)
{
	double px[3], py[3];
	if (dt.on) {
		stop_t s;
		splot_stop(dt.plot, dt.k, &s);
		*x = s.x;
		*y = s.py < 0 ? s.y : (v->ymin + v->ymax) / 2;
		return *x >= v->xmin && *x <= v->xmax && *y >= v->ymin && *y <= v->ymax;
	}
	if (!tr.on)
		return false;
	point(tr.cur, tr.x, 0, px, py);
	*x = px[0];
	*y = py[0];
	return px[0] >= v->xmin && px[0] <= v->xmax && py[0] >= v->ymin && py[0] <= v->ymax;
}

/* A value read off a graph `span` wide or high; what is 0 but for rounding errors is shown as 0 */
static void fmt_coord(char *buf, double v, double span, int digits)
{
	fmt_sig(buf, fabs(v) < span * 1e-13 ? 0 : v, digits);
}

/* As many digits as fit in `width` characters */
static void fmt_fit(char *buf, double v, double span, int width)
{
	for (int d = width; d > 0; d--) {
		fmt_coord(buf, v, span, d);
		if ((int)strlen(buf) <= width)
			return;
	}
}

static double trace_step(const view_t *v)
{
	double lo, hi;
	if (is_function(tr.cur))
		return view_trace_step(v);
	if (!eq_range(curves[tr.cur].e, &lo, &hi))
		return 1;
	/* pi/48 for 0 to 2pi */
	double pis = (hi - lo) / 3.14159265358979323846;
	if (fabs(pis - floor(pis + 0.5)) < 1e-9)
		return (hi - lo) / 96;
	return nice_step((hi - lo) / 200);
}

/* Puts the cursor in the middle of the window, or at the start of t */
static void trace_home(const view_t *v)
{
	double lo, hi, st = trace_step(v);
	if (is_function(tr.cur))
		tr.x = floor((v->xmin + v->xmax) / 2 / st + 0.5) * st;
	else
		tr.x = eq_range(curves[tr.cur].e, &lo, &hi) ? lo : 0;
	tr.label[0] = 0;
}

/* Turns trace on; false if there is no curve for it */
static bool trace_on(const view_t *v)
{
	if (!ncurves) {
		strcpy(msg, "No curve to trace");
		return false;
	}
	if (!tr.on || (is_function(tr.cur) && !(tr.x >= v->xmin && tr.x <= v->xmax)))
		trace_home(v);
	tr.on = true;
	dt.on = false;
	return true;
}

static void trace_off(void)
{
	tr.on = tr.slope = tr.tangent = false;
	tr.area = AREA_OFF;
	tr.label[0] = 0;
}

/* The next statistics plot after i that can be traced; false if there is none */
static bool data_trace(int i, int dir)
{
	for (i += dir; i >= 0 && i < NPLOTS; i += dir) {
		int n = splots[i].on ? splot_stops(&splots[i]) : 0;
		if (!n)
			continue;
		trace_off();
		dt.on = true;
		dt.plot = i;
		/* a box plot's median */
		dt.k = splots[i].type != P_BOX && splots[i].type != P_BOX_OUTLIERS ? 0 : n / 2;
		return true;
	}
	return false;
}

/* From a statistics plot to the next one, or to a curve */
static void data_trace_next(const view_t *v, int dir)
{
	if (data_trace(dt.plot, dir))
		return;
	if (ncurves) {
		tr.cur = dir > 0 ? 0 : ncurves - 1;
		trace_on(v);
	}
	else
		data_trace(dir > 0 ? -1 : NPLOTS, dir);
}

static void trace_curve(const view_t *v, int dir)
{
	/* the statistics plots come after the last curve; but the table beside is for curves */
	int to = tr.cur + dir;
	if (!split && (to < 0 || to >= ncurves) && data_trace(dir > 0 ? -1 : NPLOTS, dir))
		return;
	bool was = is_function(tr.cur);
	tr.cur = (tr.cur + dir + ncurves) % ncurves;
	tr.label[0] = 0;
	/* t means something else on every curve */
	if (!was || !is_function(tr.cur))
		trace_home(v);
}

/* ---- Sliders ---- */

static struct {
	bool on, playing;
	int cur;                /* the parameter */
	int dir;
	unsigned seen;          /* the parameters used when the graph was last opened */
} sl;

static unsigned params_used(void)
{
	unsigned u = 0;
	for (int i = 0; i < NEQ; i++)
		if (eqs[i].on && eqs[i].ok)
			u |= eqs[i].params;
	return u;
}

static void slider_select(int dir)
{
	unsigned used = params_used();
	for (int n = 0; n < EXPR_PARAMS; n++) {
		sl.cur = (sl.cur + dir + EXPR_PARAMS) % EXPR_PARAMS;
		if (used >> sl.cur & 1)
			return;
	}
}

static bool sliders_on(void)
{
	unsigned used = params_used();
	if (!used) {
		strcpy(msg, "No letters a b c d k n");
		return false;
	}
	if (!(used >> sl.cur & 1))
		slider_select(1);
	return sl.on = true;
}

/* Moves the slider by n steps; while playing it turns round at the ends */
static void slider_move(int n)
{
	slider_t *s = &sliders[sl.cur];
	double x = (floor(expr_param[sl.cur] / s->step + 0.5) + n) * s->step;
	if (x > s->max || x < s->min) {
		sl.dir = -sl.dir;
		x = x > s->max ? s->max : s->min;
	}
	expr_set_param(sl.cur, fabs(x) < s->step * 1e-9 ? 0 : x);
}

/* The letters with their values, the chosen one marked, and its track below */
static void draw_sliders(int y)
{
	unsigned used = params_used();
	const slider_t *s = &sliders[sl.cur];
	char b[40], n[24];
	int x = 5;
	drect(0, y, plot_w - 1, y + 2 * LINE_H - 1, C_SELECT);
	for (int i = 0; i < EXPR_PARAMS; i++) {
		if (!(used >> i & 1))
			continue;
		fmt_sig(n, expr_param[i], 4);
		sprintf(b, "%c=%s", expr_param_names[i], n);
		int w = strlen(b) * 8;
		if (x + w > plot_w - 4)
			break;
		if (i == sl.cur)
			drect(x - 3, y + 1, x + w + 2, y + LINE_H - 1, C_TITLE);
		dtext(x, y + 2, i == sl.cur ? C_WHITE : C_BLACK, b);
		x += w + 12;
	}
	y += LINE_H;
	int x1 = 62, x2 = plot_w - 62;
	fmt_sig(b, s->min, 5);
	dtext_opt(x1 - 8, y + 1, C_GREYTXT, C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
	fmt_sig(b, s->max, 5);
	dtext(x2 + 9, y + 1, C_GREYTXT, b);
	drect(x1, y + 7, x2, y + 8, C_GREYTXT);
	double p = (expr_param[sl.cur] - s->min) / (s->max - s->min);
	int k = x1 + (int)((p < 0 ? 0 : p > 1 ? 1 : p) * (x2 - x1));
	drect(k - 3, y + 2, k + 3, y + 13, C_TITLE);
}

/* ---- The table beside the plot ---- */

#define SPLIT_W 236

static void draw_table(const view_t *v)
{
	enum { ROW = 15 };
	int x0 = plot_w + 2, cw = (SCREEN_W - x0) / 2, chars = cw / 8 - 1;
	double w = v->xmax - v->xmin, h = v->ymax - v->ymin, x[3], y[3];
	char b[40];
	drect(plot_w, 0, SCREEN_W - 1, PLOT_H - 1, C_WHITE);
	drect(plot_w, 0, plot_w + 1, PLOT_H - 1, C_FKEY);
	drect(x0, 0, SCREEN_W - 1, 17, C_FKEY);
	if (!tr.on)
		return;
	bool fn = is_function(tr.cur);
	double st = trace_step(v), base = floor(tr.x / st + 1e-6);
	bool on_step = fabs(tr.x / st - floor(tr.x / st + 0.5)) < 1e-6;
	dtext_opt(x0 + cw - 6, 3, C_WHITE, C_NONE, DTEXT_RIGHT, DTEXT_TOP, "x", -1);
	if (fn)
		curve_name(b, tr.cur);
	else
		strcpy(b, "y");
	dtext_opt(SCREEN_W - 6, 3, C_WHITE, C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
	for (int i = -6; i <= 6; i++) {
		int ry = 19 + (i + 6) * ROW - (i == 6 ? 0 : 0);
		if (ry + ROW > PLOT_H)
			break;
		/* the cursor's row in the middle, multiples of the step around it */
		double t = !i ? tr.x : (base + i + (!on_step && i < 0 ? 1 : 0)) * st;
		point(tr.cur, t, 0, x, y);
		if (!i)
			drect(x0, ry - 1, SCREEN_W - 1, ry + ROW - 2, C_SELECT);
		fmt_fit(b, x[0], w, chars);
		dtext_opt(x0 + cw - 6, ry, C_BLACK, C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
		fmt_fit(b, y[0], h, chars);
		dtext_opt(SCREEN_W - 6, ry, curve_color(tr.cur), C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
	}
}

/* The table over the whole screen: x and all the functions */
static void full_table(const view_t *v)
{
	enum { ROW = 15, ROWS = 12, COLS = 4 };
	static const char *const keys[6] = {"STEP", "FINER", "COARSER", "", "", "GRAPH"};
	int list[AN_CURVES], n = 0, first = 0, row = 0;
	double step = nice_step((v->xmax - v->xmin) / 20), x0, w = v->xmax - v->xmin, h = v->ymax - v->ymin;
	for (int i = 0; i < ncurves; i++)
		if (is_function(i))
			list[n++] = i;
	if (!n) {
		strcpy(msg, "The table is for y=f(x) curves");
		return;
	}
	x0 = tr.on && is_function(tr.cur) ? tr.x : 0;
	x0 = floor(x0 / step + 1e-9) * step;
	for (;;) {
		char b[40];
		int cw = 79;
		dclear(C_WHITE);
		drect(0, 0, SCREEN_W - 1, 19, C_TITLE);
		dtext_opt(cw - 6, 4, C_WHITE, C_NONE, DTEXT_RIGHT, DTEXT_TOP, "x", -1);
		drect(cw - 1, 20, cw - 1, PLOT_H - 1, C_GREYTXT);
		for (int k = 0; k < COLS && first + k < n; k++) {
			curve_name(b, list[first + k]);
			dtext_opt((k + 2) * cw - 6, 4, C_WHITE, C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
		}
		if (first + COLS < n)
			dtext(SCREEN_W - 9, 4, C_WHITE, ">");
		for (int r = 0; r < ROWS; r++) {
			double xs = x0 + r * step, x[3], y[3];
			int ry = 23 + r * ROW;
			if (fabs(xs) < step * 1e-9)
				xs = 0;
			if (r == row)
				drect(0, ry - 1, SCREEN_W - 1, ry + ROW - 2, C_SELECT);
			fmt_fit(b, xs, w, 9);
			dtext_opt(cw - 6, ry, C_BLACK, C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
			for (int k = 0; k < COLS && first + k < n; k++) {
				point(list[first + k], xs, 0, x, y);
				fmt_fit(b, y[0], h, 9);
				dtext_opt((k + 2) * cw - 6, ry, curve_color(list[first + k]), C_NONE, DTEXT_RIGHT, DTEXT_TOP, b, -1);
			}
		}
		fkey_bar(keys);
		dupdate();

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		const char *t = key_text(ev, NULL);
		double at = x0 + row * step, q;
		if (t && ev.type != KEYEV_HOLD) {
			if (prompt("x =", t, &q)) {
				x0 = q;
				row = 0;
			}
			continue;
		}
		switch (ev.key) {
		case KEY_UP:
			if (row > 0)
				row--;
			else
				x0 -= step;
			break;
		case KEY_DOWN:
			if (row < ROWS - 1)
				row++;
			else
				x0 += step;
			break;
		case KEY_LEFT:
			if (first > 0)
				first--;
			break;
		case KEY_RIGHT:
			if (first + COLS < n)
				first++;
			break;
		case KEY_F1:
			if (prompt("Step =", NULL, &q) && q > 0) {
				step = q;
				x0 = at - row * step;
			}
			break;
		case KEY_F2:
		case KEY_F3:
			/* the next of 1, 2, 5, 10; the row chosen stays */
			q = ev.key == KEY_F2 ? nice_step(step / 2.6) : nice_step(step * 1.9);
			if (q > 1e-9 && q < 1e9)
				step = q;
			x0 = at - row * step;
			break;
		case KEY_EXIT:
		case KEY_F6:
			return;
		}
	}
}

/* ---- The overlay ---- */

/* A line of the readout: the left part in the curve's colour */
static void readout(int y, const char *left, uint16_t color, const char *right)
{
	drect(0, y, plot_w - 1, y + LINE_H - 1, C_SELECT);
	int l = strlen(left) * 8, r = strlen(right) * 8;
	/* beside the table there may be room for only the longer one */
	bool fit = l + r + 14 <= plot_w;
	if (fit || l > r)
		dtext(5, y + 2, color, left);
	if (r && (fit || r >= l))
		dtext_opt(plot_w - 5, y + 2, C_BLACK, C_NONE, DTEXT_RIGHT, DTEXT_TOP, right, -1);
}

/* "2x-1" */
static void fmt_line(char *buf, double m, double b, double h)
{
	char s[32], t[32];
	fmt_sig(s, m, 6);
	fmt_coord(t, b, h, 6);
	bool no_b = !strcmp(t, "0");
	if (!strcmp(s, "0"))
		strcpy(buf, t);
	else
		sprintf(buf, "%sx%s%s", !strcmp(s, "1") ? "" : !strcmp(s, "-1") ? "-" : s,
			no_b || t[0] == '-' ? "" : "+", no_b ? "" : t);
}

/* The trace cursor: a cross; at the edge when the point is above or below the window */
static void cross(int px, int py, uint16_t color)
{
	int cy = py < 0 ? 0 : py >= PLOT_H ? PLOT_H - 1 : py;
	clip_rect(px - 7, cy - 1, px + 7, cy + 1, C_WHITE);
	clip_rect(px - 1, cy - 7, px + 1, cy + 7, C_WHITE);
	clip_rect(px - 6, cy, px + 6, cy, C_BLACK);
	clip_rect(px, cy - 6, px, cy + 6, C_BLACK);
	clip_rect(px - 2, cy - 2, px + 2, cy + 2, C_BLACK);
	clip_rect(px - 1, cy - 1, px + 1, cy + 1, color);
}

static void overlay(const view_t *v)
{
	stop_t stop;
	char a[40], b[40], c[40], left[80], right[120];
	double X[3] = {0}, Y[3] = {0}, w = v->xmax - v->xmin, h = v->ymax - v->ymin, m = 0;
	int lines = (msg[0] ? 1 : 0) + (sl.on ? 2 : 0), py = -1;
	bool defined = false;

	if (tr.on) {
		uint16_t color = curve_color(tr.cur);
		lines += 1 + tr.slope + tr.tangent + (tr.area != AREA_OFF);
		if (tr.area >= AREA_TO) {
			double to = tr.area == AREA_TO ? tr.x : tr.to;
			plot_hatch(v, curves[tr.cur].e, curves[tr.cur].member, tr.other >= 0 ? curves[tr.other].e : NULL,
				tr.other >= 0 ? curves[tr.other].member : 0, tr.from, to);
			dotted_column(px_of(v, tr.from), C_BLACK);
			dotted_column(px_of(v, to), C_BLACK);
		}
		point(tr.cur, tr.x, tr.slope || tr.tangent ? 1 : 0, X, Y);
		m = Y[1] / X[1];
		if (fabs(m) * w < 1e-13 * h)
			m = 0;
		defined = isfinite(X[0]) && isfinite(Y[0]);
		int px = defined ? px_of(v, X[0]) : 0;
		if (!defined) {
			if (is_function(tr.cur))
				dotted_column(px_of(v, tr.x), C_LABEL);
		}
		else {
			py = py_of(v, Y[0]);
			if (tr.tangent && isfinite(m))
				plot_line(0, py_of(v, Y[0] + m * (v->xmin - X[0])), plot_w - 1,
					py_of(v, Y[0] + m * (v->xmax - X[0])), 1, C_BLACK);
			else if (tr.tangent && X[1] == 0)
				clip_rect(px, 0, px, PLOT_H - 1, C_BLACK);
			cross(px, py, color);
		}
	}
	if (dt.on) {
		splot_stop(dt.plot, dt.k, &stop);
		lines++;
		defined = true;
		py = stop.py < 0 ? py_of(v, stop.y) : stop.py;
		cross(px_of(v, stop.x), py, palette[splots[dt.plot].color]);
	}
	if (!lines)
		return;

	/* The readout is at the bottom, unless the cursor is there */
	int y = PLOT_H - lines * LINE_H;
	if (defined && py >= y - 8)
		y = 0;
	if (msg[0]) {
		readout(y, msg, C_RED, "");
		y += LINE_H;
	}
	if (dt.on) {
		readout(y, stop.left, palette[splots[dt.plot].color], stop.right);
		y += LINE_H;
	}
	if (tr.on) {
		uint16_t color = curve_color(tr.cur);
		if (tr.area == AREA_FROM)
			readout(y, "Area from here?", C_BLACK, split ? "EXE" : "arrows or number, EXE");
		else if (tr.area != AREA_OFF) {
			double s, to = tr.area == AREA_TO ? tr.x : tr.to;
			an_curve_t f = an_curve(tr.cur), g = an_curve(tr.other >= 0 ? tr.other : 0);
			/* while moving, a rough value is good enough */
			an_area_t r = an_area(&f, tr.other >= 0 ? &g : NULL, tr.from, to, tr.area == AREA_TO ? 12 : 150, &s);
			fmt_sig(a, s, split ? 6 : 9);
			sprintf(right, "%s%s", r == AN_ROUGH ? "~" : "", r == AN_UNDEFINED ? "undef" : a);
			fmt_coord(a, tr.from, w, split ? 3 : 5);
			fmt_coord(b, to, w, split ? 3 : 5);
			sprintf(left, "Area %s to %s", a, b);
			readout(y, left, color, right);
		}
		if (tr.area != AREA_OFF)
			y += LINE_H;
		if (tr.slope) {
			fmt_sig(a, m, 9);
			sprintf(right, "dy/dx=%s", a);
			readout(y, "Slope", color, right);
			y += LINE_H;
		}
		if (tr.tangent) {
			if (isfinite(m))
				fmt_line(a, m, Y[0] - m * X[0], h);
			fmt_coord(b, X[0], w, 6);
			sprintf(right, "%s%s", isfinite(m) ? "y=" : defined && X[1] == 0 ? "x=" : "undef",
				isfinite(m) ? a : defined && X[1] == 0 ? b : "");
			readout(y, "Tangent", color, right);
			y += LINE_H;
		}
		curve_name(c, tr.cur);
		sprintf(left, "%s %s", c, tr.label);
		bool fn = is_function(tr.cur);
		fmt_coord(a, fn ? tr.x : X[0], w, fn ? 9 : 6);
		fmt_coord(b, Y[0], h, fn ? 9 : 6);
		if (fn && split)
			right[0] = 0;   /* the table has them */
		else if (fn)
			sprintf(right, "x=%s y=%s", a, b);
		else {
			fmt_coord(c, tr.x, 1, 6);
			if (split)
				sprintf(right, "t=%s", c);
			else
				sprintf(right, "t=%s x=%s y=%s", c, a, b);
		}
		readout(y, left, color, right);
		y += LINE_H;
	}
	if (sl.on)
		draw_sliders(y);
}

/* The time of the last redraw, in the top right corner */
static void draw_time(void)
{
	char p[16], l[16], buf[64];
	fmt_ms(p, timing.plot_us);
	fmt_ms(l, timing.lcd_us);
	uint32_t frame = timing.plot_us + timing.lcd_us;
	int fps = frame ? (int)(1000000 / frame) : 0;
	if (split)
		sprintf(buf, "%s ms  %d fps", p, fps);
	else
		sprintf(buf, "plot %s ms  lcd %s ms  %d fps", p, l, fps);
	font_t const *old = dfont(NULL);
	int w, h;
	dsize(buf, NULL, &w, &h);
	drect(plot_w - w - 6, 0, plot_w - 1, h + 3, C_WHITE);
	dtext_opt(plot_w - 3, 2, C_LABEL, C_NONE, DTEXT_RIGHT, DTEXT_TOP, buf, -1);
	dfont(old);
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
	double x, y, cx = (v->xmin + v->xmax) / 2, cy = (v->ymin + v->ymax) / 2;
	if (cursor(v, &x, &y)) {
		cx = x;
		cy = y;
	}
	else if (tr.on && x >= v->xmin && x <= v->xmax)
		cx = x;
	view_t to = *v;
	view_scale(&to, cx, cy, fx, fy);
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

/* The window that shows the statistics plots; without them the y range that shows the functions; or, if there are only curves in t, both ranges */
static bool fit(view_t *v)
{
	view_t data = *v;
	if (splots_fit(&data, legend_lines()))
		return set_view(v, &data, true);
	enum { STEPS = 200, MAX = 3000 };
	static float xs[MAX], ys[MAX];
	int n = 0;
	bool functions = false;
	for (int c = 0; c < ncurves; c++)
		functions |= is_function(c);
	for (int c = 0; c < ncurves; c++) {
		double lo = 0, hi = 0;
		if (is_function(c) != functions || (!functions && !eq_range(curves[c].e, &lo, &hi)))
			continue;
		int steps = functions ? plot_w : STEPS;
		expr_member = curves[c].member;
		for (int i = 0; i < steps && n < MAX; i++) {
			ff x, y, t = functions ? plot_xs[i] : ff_of((float)(lo + (hi - lo) * i / (STEPS - 1)));
			if (eq_point_ff(curves[c].e, t, &x, &y)) {
				xs[n] = ff_float(x);
				ys[n++] = ff_float(y);
			}
		}
		expr_member = 0;
	}
	view_t to = *v;
	if (!view_fit_y(&to, ys, n)) {
		strcpy(msg, "Nothing to fit");
		return false;
	}
	if (!functions) {
		view_t x;
		view_fit_y(&x, xs, n);
		to.xmin = x.ymin;
		to.xmax = x.ymax;
		view_square_out(&to);
	}
	return set_view(v, &to, true);
}

static void restore_plot(const view_t *v)
{
	timing_t t;
	if (snapshot)
		memcpy(gint_vram, snapshot, SCREEN_W * PLOT_H * 2);
	else
		plot_render(v, &t, fine);
}

/* Box zoom: a corner, then the opposite one */
static bool box_zoom(view_t *v)
{
	int x = plot_w / 2, y = PLOT_H / 2, x1 = -1, y1 = -1, held = 0;
	const char *what = "Box: first corner";
	double cx, cy;
	if (cursor(v, &cx, &cy)) {
		x = px_of(v, cx);
		y = py_of(v, cy);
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
				double sx = (v->xmax - v->xmin) / plot_w, sy = (v->ymax - v->ymin) / PLOT_H;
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
		x = x < 0 ? 0 : x >= plot_w ? plot_w - 1 : x;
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
		const char *t = key_text(ev, NULL);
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
static const char *const slider_tabs[6] = {"PLAY", "MIN", "MAX", "STEP", "", "DONE"};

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
		{"Box", NULL, -1, 0}, {"In", "+", -1, 0}, {"Out", "-", -1, 0}, {"Fit", NULL, -1, 0},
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
	case FIT:    return fit(v);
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
	for (int i = 0; i < ncurves; i++) {
		double p;
		if (i == tr.cur || !an_nearest(tr.cur, AN_CROSS, i, tr.x, &p))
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
	menu_item_t items[10];
	char names[10][8];
	int which[10], n = 0;
	items[n] = (menu_item_t){"to the x axis", NULL, -1, C_BLACK};
	which[n++] = -1;
	for (int i = 0; i < ncurves && n < 10; i++)
		if (i != tr.cur && is_function(i)) {
			curve_name(names[n], i);
			items[n] = (menu_item_t){names[n], NULL, -1, curve_color(i)};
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

/* The point a slope field's solution goes through, chosen with the arrows; it is written into the
   equation. */
static bool pick_solution(const view_t *v)
{
	equation_t *e = NULL;
	for (int i = 0; i < NEQ && !e; i++)
		if (eqs[i].on && eqs[i].ok && eqs[i].kind == K_SLOPES)
			e = &eqs[i];
	if (!e) {
		strcpy(msg, "Needs a slope field y'=...");
		return false;
	}
	double x, y, w = v->xmax - v->xmin, h = v->ymax - v->ymin, sx = nice_step(w / plot_w), sy = nice_step(h / PLOT_H);
	if (!eq_start(e, &x, &y) || x < v->xmin || x > v->xmax || y < v->ymin || y > v->ymax) {
		x = floor((v->xmin + v->xmax) / 2 / sx + 0.5) * sx;
		y = floor((v->ymin + v->ymax) / 2 / sy + 0.5) * sy;
	}
	int held = 0;
	for (;;) {
		char a[24], b[24], buf[60];
		restore_plot(v);
		plot_solution(v, e, x, y, 2);
		int px = px_of(v, x), py = py_of(v, y);
		clip_rect(px - 6, py, px + 6, py, C_BLACK);
		clip_rect(px, py - 6, px, py + 6, C_BLACK);
		fmt_coord(a, x, w, 6);
		fmt_coord(b, y, h, 6);
		sprintf(buf, "x=%s y=%s", a, b);
		readout(py > PLOT_H - 30 ? 0 : PLOT_H - LINE_H, split ? "" : "Solution: EXE", C_BLACK, buf);
		dupdate();

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		held = ev.type == KEYEV_HOLD ? held + 1 : 0;
		int k = held > 6 ? 5 : held ? 2 : 1;
		switch (ev.key) {
		case KEY_LEFT:  x = (floor(x / sx + 0.5) - k) * sx; break;
		case KEY_RIGHT: x = (floor(x / sx + 0.5) + k) * sx; break;
		case KEY_UP:    y = (floor(y / sy + 0.5) + k) * sy; break;
		case KEY_DOWN:  y = (floor(y / sy + 0.5) - k) * sy; break;
		case KEY_EXIT:
			return false;
		case KEY_EXE: {
			if (held)
				break;
			int n = strcspn(e->text, "|");
			sprintf(buf, "|%s,%s", a, b);
			if (n + strlen(buf) > TEXT_MAX) {
				strcpy(msg, "The equation is too long");
				return false;
			}
			strcpy(e->text + n, buf);
			eqs_compile();
			return true;
		}
		}
		x = fmin(fmax(x, v->xmin), v->xmax);
		y = fmin(fmax(y, v->ymin), v->ymax);
	}
}

static bool analyze_menu(const view_t *v)
{
	enum { ROOT, EXTREMUM, CROSS, INFLECTION, SLOPE, TANGENT, AREA, SOLUTION, N };
	const menu_item_t items[N] = {
		{"Root", NULL, -1, 0}, {"Min / max", NULL, -1, 0}, {"Intersection", NULL, -1, 0},
		{"Inflection", NULL, -1, 0}, {"Slope", NULL, tr.on && tr.slope, 0},
		{"Tangent", NULL, tr.on && tr.tangent, 0}, {"Area", NULL, -1, 0}, {"Solution of y'", NULL, -1, 0},
	};
	int k = menu(2, items, N), other = -1;
	if (k == SOLUTION)
		return pick_solution(v);
	if (k < 0 || !trace_on(v))
		return false;
	if (k == SLOPE) {
		tr.slope = !tr.slope;
		return false;
	}
	if (k == TANGENT) {
		tr.tangent = !tr.tangent;
		return false;
	}
	if (!is_function(tr.cur)) {
		strcpy(msg, "Only for y=f(x) curves");
		return false;
	}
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
			strcpy(msg, "No min or max in the window");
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
			strcpy(msg, "No intersection");
		else {
			strcpy(tr.label, "meets ");
			curve_name(tr.label + 6, other);
		}
		break;
	default:
		start_area(v);
		return false;
	}
	if (found)
		tr.x = x;
	return false;
}

static bool view_menu(const view_t *v, bool *statistics)
{
	enum { SLIDERS, SPLIT, TABLE, GRID, LEGEND, TIME, BENCH, STATISTICS, N };
	const menu_item_t items[N] = {
		{"Sliders", "VARS", -1, 0}, {"Table beside", NULL, split, 0}, {"Full table", NULL, -1, 0},
		{"Grid", NULL, show_grid, 0}, {"Legend", NULL, show_legend, 0},
		{"Redraw time", NULL, show_time, 0}, {"Benchmark", NULL, -1, 0},
		{"Statistics", "OPTN", -1, 0},
	};
	switch (menu(3, items, N)) {
	case SLIDERS:
		if (sl.on)
			sl.on = false;
		else
			sliders_on();
		return false;
	case SPLIT:
		if (!split && !trace_on(v))
			return false;
		split = !split;
		plot_w = split ? SPLIT_W : PLOT_W;
		return true;
	case TABLE:  full_table(v); return true;
	case GRID:   show_grid = !show_grid; return true;
	case LEGEND: show_legend = !show_legend; return true;
	case TIME:   show_time = !show_time; return true;
	case BENCH:  benchmark(v); return true;
	case STATISTICS: *statistics = true; return false;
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
	if (!is_function(tr.cur)) {
		strcpy(msg, "Only for y=f(x) curves");
		return;
	}
	/* from the window's edge if trace was off: the first press shows the first point */
	double x = was_on ? tr.x : dir > 0 ? v->xmin - an_eps() * 2 : v->xmax + an_eps() * 2;
	for (;;) {
		double best = dir * 1e30, p, at[3 + AN_CURVES], X[3], Y[3];
		for (int k = 0; k < 3 + ncurves; k++) {
			an_kind_t kind = k == 0 ? AN_ROOT : k == 1 ? AN_EXTREMUM : k == 2 ? AN_INFLECTION : AN_CROSS;
			int o = k - 3;
			at[k] = NAN;
			if (o == tr.cur || !an_next(tr.cur, kind, o, x, dir, best + dir * an_eps(), &p))
				continue;
			at[k] = p;
			if ((best - p) * dir > 0)
				best = p;
		}
		if (fabs(best) >= 1e30) {
			strcpy(msg, dir > 0 ? "No more points here ->" : "<- No more points here");
			return;
		}
		x = best;
		point(tr.cur, x, 0, X, Y);
		if (!(Y[0] >= v->ymin && Y[0] <= v->ymax))
			continue;
		tr.x = x;
		/* it may be several things at once (sin at 0) */
		tr.label[0] = 0;
		for (int k = 0; k < 3 + ncurves && strlen(tr.label) < 12; k++) {
			char name[12];
			if (!(fabs(at[k] - best) <= an_eps()))
				continue;
			if (k < 3)
				strcpy(name, k == 0 ? "Root" : k == 2 ? "Infl." : an_is_max(tr.cur, x) ? "Max" : "Min");
			else {
				name[0] = '=';
				curve_name(name + 1, k - 3);
			}
			if (tr.label[0])
				strcat(tr.label, ",");
			strcat(tr.label, name);
		}
		return;
	}
}

/* ---- Keys ---- */

/* Keys while the sliders are shown; false if it isn't one of theirs */
static bool slider_key(key_event_t ev, int held, bool *draw)
{
	slider_t *s = &sliders[sl.cur];
	bool hold = ev.type == KEYEV_HOLD;
	double x;
	const char *t = ev.shift || ev.key == KEY_ADD || ev.key == KEY_SUB || hold ? NULL : key_text(ev, NULL);
	if (t) {
		char name[8] = "a =";
		name[0] = expr_param_names[sl.cur];
		if (prompt(name, t, &x)) {
			expr_set_param(sl.cur, x);
			/* the slider reaches it */
			s->min = fmin(s->min, x);
			s->max = fmax(s->max, x);
			*draw = true;
		}
		return true;
	}
	if (ev.shift)
		return false;
	switch (ev.key) {
	case KEY_LEFT:
	case KEY_RIGHT:
		slider_move((ev.key == KEY_LEFT ? -1 : 1) * (held > 40 ? 3 : 1));
		*draw = true;
		return true;
	case KEY_UP:
	case KEY_DOWN:
		slider_select(ev.key == KEY_UP ? -1 : 1);
		return true;
	}
	if (hold)
		return false;
	switch (ev.key) {
	case KEY_F1:
	case KEY_EXE:
		sl.playing = true;
		sl.dir = expr_param[sl.cur] >= s->max ? -1 : 1;
		return true;
	case KEY_F2:
		if (prompt("Min =", NULL, &x) && x < s->max)
			s->min = x;
		return true;
	case KEY_F3:
		if (prompt("Max =", NULL, &x) && x > s->min)
			s->max = x;
		return true;
	case KEY_F4:
		if (prompt("Step =", NULL, &x) && x > 0)
			s->step = x;
		return true;
	case KEY_F5:
		return true;
	case KEY_F6:
	case KEY_EXIT:
	case KEY_VARS:
		sl.on = false;
		return true;
	}
	return false;
}

/* Keys that move the trace cursor; false if it isn't one */
static bool trace_key(view_t *v, key_event_t ev, int held, bool *draw)
{
	/* Holding LEFT or RIGHT speeds up */
	int steps = held > 25 ? 6 : held > 8 ? 3 : 1;
	double st = trace_step(v), x, lo, hi;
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
			trace_curve(v, ev.key == KEY_UP ? -1 : 1);
		return true;
	default: {
		const char *t = ev.type == KEYEV_HOLD ? NULL : key_text(ev, NULL);
		if (!t)
			return false;
		if (!prompt(is_function(tr.cur) ? "x =" : "t =", t, &x))
			return true;
		if (fabs(x) > 1e8) {
			strcpy(msg, "Too far away");
			return true;
		}
		tr.x = x;
	}
	}
	tr.label[0] = 0;
	if (is_function(tr.cur)) {
		*draw = show_x(v, tr.x);
		if (tr.x < v->xmin || tr.x > v->xmax)   /* couldn't go there: zoom limit */
			tr.x = (v->xmin + v->xmax) / 2;
	}
	else if (eq_range(curves[tr.cur].e, &lo, &hi))
		tr.x = tr.x < lo ? lo : tr.x > hi ? hi : tr.x;
	return true;
}

static void display(const view_t *v)
{
	if (show_time)
		draw_time();
	overlay(v);
	if (split)
		draw_table(v);
	fkey_bar(sl.on ? slider_tabs : tabs);
	if (sl.on ? sl.playing : tr.on || dt.on)
		fkey_tab(0, sl.on ? "STOP" : tabs[0], true);
	if (sl.on && !sl.playing)
		fkey_tab(0, slider_tabs[0], false);
	uint32_t t0 = prof_now();
	dupdate();
	timing.lcd_us = prof_us(t0, prof_now());
}

/* Draws the plot, and keeps a copy to put the overlay on */
static void draw_plot(const view_t *v, bool f)
{
	fine = f;
	plot_render(v, &timing, fine);
	if (snapshot)
		memcpy(snapshot, gint_vram, SCREEN_W * PLOT_H * 2);
}

screen_t graph_screen(view_t *v, bool fit_data)
{
	bool draw = true;
	int held = 0;
	if (!snapshot)
		snapshot = malloc(SCREEN_W * PLOT_H * 2);
	nhistory = 0;
	msg[0] = 0;
	sl.playing = false;
	/* The equations may have been edited: curves are found again by their numbers */
	int before = ncurves;
	list_curves(v);
	if (fit_data) {
		fit(v);
		trace_off();
		dt.on = false;
	}
	if (dt.on && !(splots[dt.plot].on && dt.k < splot_stops(&splots[dt.plot])))
		dt.on = false;
	if (!ncurves) {
		trace_off();
		split = false;
		plot_w = PLOT_W;
	}
	if (ncurves != before || (tr.on && !is_function(tr.cur)))
		tr.area = AREA_OFF;
	tr.label[0] = 0;
	/* Sliders appear by themselves when there are new letters */
	unsigned used = params_used();
	if (!used)
		sl.on = false;
	else if ((used & ~sl.seen) || (sl.on && !(used >> sl.cur & 1)))
		sliders_on();
	sl.seen = used;

	for (;;) {
		bool relations = plot_has_relations();
		if (draw) {
			list_curves(v);
			draw_plot(v, !relations);
		}
		else
			restore_plot(v);
		draw = false;
		display(v);

		/* With relations, draw them finely if no key comes first; while playing, go on */
		static volatile int now = 1;
		key_event_t ev = {.type = KEYEV_NONE};
		if (sl.playing || !fine)
			ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, &now);
		if (sl.playing) {
			if (ev.type == KEYEV_NONE) {
				slider_move(sl.dir);
				draw = true;
				continue;
			}
			sl.playing = false;
			if (ev.key == KEY_F1 || ev.key == KEY_EXE)
				continue;
		}
		else if (ev.type == KEYEV_NONE) {
			if (!fine) {
				draw_plot(v, true);
				display(v);
			}
			ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		}

		bool hold = ev.type == KEYEV_HOLD;
		held = hold ? held + 1 : 0;
		msg[0] = 0;

		if (sl.on && slider_key(ev, held, &draw))
			continue;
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
			if (trace_key(v, ev, held, &draw))
				continue;
		}
		else if (dt.on && (ev.key == KEY_LEFT || ev.key == KEY_RIGHT)) {
			int n = splot_stops(&splots[dt.plot]);
			stop_t s;
			dt.k += (ev.key == KEY_LEFT ? -1 : 1) * (held > 25 ? 3 : 1);
			dt.k = dt.k < 0 ? 0 : dt.k >= n ? n - 1 : dt.k;
			splot_stop(dt.plot, dt.k, &s);
			draw = show_x(v, s.x);
			continue;
		}
		else if (dt.on && (ev.key == KEY_UP || ev.key == KEY_DOWN)) {
			data_trace_next(v, ev.key == KEY_UP ? -1 : 1);
			continue;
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
			if (dt.on)
				dt.on = false;
			else if (tr.on) {
				trace_off();
				if (split) {
					split = false;
					plot_w = PLOT_W;
					draw = true;
				}
			}
			else if (ncurves || !data_trace(-1, 1))
				trace_on(v);
			break;
		case KEY_F2: draw = zoom_menu(v); break;
		case KEY_F3: draw = analyze_menu(v); break;
		case KEY_F4: {
			bool statistics = false;
			draw = view_menu(v, &statistics);
			if (statistics)
				return S_DATA;
			break;
		}
		case KEY_OPTN:
			return S_DATA;
		case KEY_F5: next_point(v, 1); break;
		case KEY_VARS: sliders_on(); break;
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
			/* one step back: the area, the table, the trace, the graph */
			if (tr.area != AREA_OFF)
				tr.area = AREA_OFF;
			else if (split) {
				split = false;
				plot_w = PLOT_W;
				draw = true;
			}
			else if (tr.on)
				trace_off();
			else if (dt.on)
				dt.on = false;
			else
				return S_LIST;
			break;
		case KEY_F6:
			return S_LIST;
		}
	}
}
