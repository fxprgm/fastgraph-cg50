// Drawing the plot: see plot.h. All of it in single precision (ff.h), for speed.

#include "plot.h"
#include "ink.h"
#include "num.h"
#include "prof.h"
#include "statplot.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_GRID    C_RGB(27, 27, 28)
#define C_AXIS    C_RGB(8, 8, 10)
#define C_LABEL   C_RGB(9, 9, 12)

bool show_grid = true, show_legend = true;

void clip_rect(int x1, int y1, int x2, int y2, int color)
{
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 >= plot_w) x2 = plot_w - 1;
	if (y2 >= PLOT_H) y2 = PLOT_H - 1;
	if (x1 <= x2 && y1 <= y2)
		drect(x1, y1, x2, y2, color);
}

int px_of(const view_t *v, double x)
{
	double p = (x - v->xmin) * plot_w / (v->xmax - v->xmin);
	return p < -1000 ? -1000 : p > 2000 ? 2000 : (int)floor(p + 0.5);
}

int py_of(const view_t *v, double y)
{
	double p = (v->ymax - y) * PLOT_H / (v->ymax - v->ymin);
	return p < -1000 ? -1000 : p > 2000 ? 2000 : (int)floor(p + 0.5);
}

/* In 1/INK of a pixel, for ink.h; for points not far from the window */
int ink_x(const view_t *v, double x)
{
	return (int)floor(((x - v->xmin) * plot_w / (v->xmax - v->xmin) - 0.5) * INK + 0.5);
}

int ink_y(const view_t *v, double y)
{
	return (int)floor(((v->ymax - y) * PLOT_H / (v->ymax - v->ymin) - 0.5) * INK + 0.5);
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
	float px0 = (kx0 * stx - v->xmin) * plot_w / (v->xmax - v->xmin) + 0.5;
	float py0 = (v->ymax - ky0 * sty) * PLOT_H / (v->ymax - v->ymin) + 0.5;
	float dpx = stx * plot_w / (v->xmax - v->xmin), dpy = sty * PLOT_H / (v->ymax - v->ymin);

	bool no_y = splots_no_y();
	if (show_grid) {
		for (int k = kx0; k <= kx1; k++) {
			int px = (int)(px0 + (k - kx0) * dpx);
			clip_rect(px, 0, px, PLOT_H - 1, C_GRID);
		}
		for (int k = ky0; k <= ky1 && !no_y; k++) {
			int py = (int)(py0 - (k - ky0) * dpy);
			clip_rect(0, py, plot_w - 1, py, C_GRID);
		}
	}
	clip_rect(ax, 0, ax, PLOT_H - 1, C_AXIS);
	clip_rect(0, ay, plot_w - 1, ay, C_AXIS);

	/* labels in the small font, along the axes (or the edges when an axis is off screen) */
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
		int w = small_width(buf);
		px = px < w / 2 + 1 ? w / 2 + 1 : px > plot_w - w / 2 - 2 ? plot_w - w / 2 - 2 : px;
		draw_small(px, ly, C_LABEL, DTEXT_CENTER, buf);
	}
	int lx = ax < 0 ? 3 : ax > plot_w - 40 ? plot_w - 3 : ax + 4;
	int halign = ax > plot_w - 40 ? DTEXT_RIGHT : DTEXT_LEFT;
	for (int k = ky0; k <= ky1 && !no_y; k++) {
		int py = (int)(py0 - (k - ky0) * dpy);
		if (!k || py < 6 || py > PLOT_H - 6)
			continue;
		clip_rect(ax - 2, py, ax + 2, py, C_AXIS);
		fmt_dec(buf, k * my, ey);
		draw_small(lx, py - SMALL_H / 2, C_LABEL, halign, buf);
	}
}

ff plot_xs[PLOT_W];

static void columns(const view_t *v)
{
	double dx = (v->xmax - v->xmin) / plot_w;
	ff x0 = ff_of((float)(v->xmin + dx / 2)), d = ff_of((float)dx);
	for (int px = 0; px < plot_w; px++)
		plot_xs[px] = ff_add(x0, ff_mul(ff_from_int(px), d));
}

/* The window as pixel = (x - x0) * sx, (y0 - y) * sy */
typedef struct {
	ff x0, y0, sx, sy;
	ff dx, dy;      /* the size of a pixel */
} map_t;

static map_t map_of(const view_t *v)
{
	double sx = plot_w / (v->xmax - v->xmin), sy = PLOT_H / (v->ymax - v->ymin);
	return (map_t){
		ff_of((float)v->xmin), ff_of((float)v->ymax), ff_of((float)sx), ff_of((float)sy),
		ff_of((float)(1 / sx)), ff_of((float)(1 / sy)),
	};
}

/* In 1/INK of a pixel, from the centre of the first pixel */
#define FAR (4000 * INK)

static int map_x(const map_t *m, ff x)
{
	return ff_to_int_clamp(ff_mul(ff_sub(ff_mul(ff_sub(x, m->x0), m->sx), ff_of(0.5f)), ff_of(INK)), -FAR, FAR);
}

static int map_y(const map_t *m, ff y)
{
	return ff_to_int_clamp(ff_mul(ff_sub(ff_mul(ff_sub(m->y0, y), m->sy), ff_of(0.5f)), ff_of(INK)), -FAR, FAR);
}

/* x or y of the centre of a pixel */
static ff unmap_x(const map_t *m, int px)
{
	return ff_add(m->x0, ff_mul(ff_add(ff_from_int(px), ff_of(0.5f)), m->dx));
}

static ff unmap_y(const map_t *m, int py)
{
	return ff_sub(m->y0, ff_mul(ff_add(ff_from_int(py), ff_of(0.5f)), m->dy));
}

/* Whether a segment lies entirely beyond one edge of the plot */
static bool beyond(int x1, int y1, int x2, int y2)
{
	enum { M = 8 * INK };
	int w = plot_w * INK + M, h = PLOT_H * INK + M;
	return (x1 < -M && x2 < -M) || (y1 < -M && y2 < -M) || (x1 > w && x2 > w) || (y1 > h && y2 > h);
}

static void line(int x1, int y1, int x2, int y2, int width, bool dashed)
{
	if (!beyond(x1, y1, x2, y2))
		ink_line(x1, y1, x2, y2, width, dashed);
}

/* A curve made of many short segments: those shorter than a few pixels are put together, as each
   line costs time. trail() continues where the last one ended, or starts elsewhere; trail_end()
   draws the rest. */
static struct {
	bool on;
	int x0, y0, x, y;       /* what isn't drawn yet */
	int width;
} tail;

static void trail_end(void)
{
	if (tail.on)
		line(tail.x0, tail.y0, tail.x, tail.y, tail.width, false);
	tail.on = false;
}

static void trail(int x1, int y1, int x2, int y2, int width)
{
	enum { SHORT = 5 * INK / 2 };
	if (!tail.on || tail.x != x1 || tail.y != y1) {
		trail_end();
		tail.x0 = x1;
		tail.y0 = y1;
		tail.width = width;
	}
	else if (abs(x2 - tail.x0) + abs(y2 - tail.y0) < abs(x1 - tail.x0) + abs(y1 - tail.y0)) {
		/* it turns back: the tip belongs to the curve */
		trail_end();
		tail.x0 = x1;
		tail.y0 = y1;
	}
	tail.on = true;
	tail.x = x2;
	tail.y = y2;
	if (abs(x2 - tail.x0) + abs(y2 - tail.y0) >= SHORT) {
		trail_end();
		tail.on = true;
		tail.x0 = x2;
		tail.y0 = y2;
	}
}

/* A function, sampled once per pixel column. */
static int function(const view_t *v, const equation_t *e)
{
	enum { LOW = -2 * PLOT_H * INK, HIGH = 3 * PLOT_H * INK, BOTTOM = PLOT_H * INK };
	static int ys[PLOT_W];
	static bool joined[PLOT_W];
	/* half a pixel up: ys[] is from the centre of the first row */
	ff ymax = ff_of((float)(v->ymax - (v->ymax - v->ymin) / (2 * PLOT_H)));
	ff sy = ff_of((float)(PLOT_H * INK / (v->ymax - v->ymin)));

	for (int px = 0; px < plot_w; px++) {
		ff y = expr_eval(&e->code, plot_xs[px]);
		joined[px] = false;
		ys[px] = INK_NONE;
		if (!ff_finite(y))
			continue;
		int py = ff_to_int_clamp(ff_mul(ff_sub(ymax, y), sy), LOW, HIGH);
		ys[px] = py;
		if (!px || ys[px - 1] == INK_NONE)
			continue;
		/* A segment crossing the whole plot may be a pole (tan, 1/x) rather than a steep curve:
		   then the value halfway between the columns is not between the two ends. */
		int prev = ys[px - 1];
		joined[px] = true;
		if ((prev < 0 && py >= BOTTOM) || (py < 0 && prev >= BOTTOM)) {
			ff ym = expr_eval(&e->code, ff_mul(ff_add(plot_xs[px - 1], plot_xs[px]), ff_of(0.5f)));
			int pm = ff_finite(ym) ? ff_to_int_clamp(ff_mul(ff_sub(ymax, ym), sy), 2 * LOW, 2 * HIGH) : 3 * LOW;
			int a = prev < py ? prev : py, b = prev < py ? py : prev;
			joined[px] = pm >= a && pm <= b;
		}
	}
	ink_curve(ys, joined, plot_w, e->width);
	return plot_w;
}

/* ---- Parametric and polar curves ---- */

typedef struct {
	const equation_t *e;
	map_t m;
	int points;
} path_t;

typedef struct {
	ff t;
	int x, y;
	bool ok;
} spot_t;

static spot_t spot(path_t *p, ff t)
{
	ff x, y;
	spot_t s = {.t = t};
	p->points++;
	s.ok = eq_point_ff(p->e, t, &x, &y);
	if (s.ok) {
		s.x = map_x(&p->m, x);
		s.y = map_y(&p->m, y);
	}
	return s;
}

/* Joins two points, by way of the ones between them while they are far apart */
static void join(path_t *p, const spot_t *a, const spot_t *b, int depth)
{
	if (!a->ok && !b->ok)
		return;
	bool both = a->ok && b->ok;
	if (both && beyond(a->x, a->y, b->x, b->y))
		return;
	int d = both ? abs(a->x - b->x) + abs(a->y - b->y) : 1000;
	if (d > 7 * INK && depth < 6) {
		spot_t c = spot(p, ff_mul(ff_add(a->t, b->t), ff_of(0.5f)));
		join(p, a, &c, depth + 1);
		join(p, &c, b, depth + 1);
	}
	else if (both && d < 150 * INK)       /* else a pole */
		trail(a->x, a->y, b->x, b->y, p->e->width);
}

static int path(const view_t *v, const equation_t *e)
{
	double lo, hi;
	if (!eq_range(e, &lo, &hi))
		return 0;
	path_t p = {e, map_of(v), 0};
	double turns = (hi - lo) / 6.2831853;
	int n = turns < 0.5 ? 128 : turns > 12 ? 3072 : (int)(turns * 256);
	ff t0 = ff_of((float)lo), dt = ff_of((float)((hi - lo) / n));
	spot_t a = spot(&p, t0);
	for (int i = 1; i <= n; i++) {
		spot_t b = spot(&p, i == n ? ff_of((float)hi) : ff_add(t0, ff_mul(ff_from_int(i), dt)));
		join(&p, &a, &b, 0);
		a = b;
	}
	trail_end();
	return p.points;
}

/* ---- Relations: marching squares ---- */

#define CELL 4
#define NODES_X (PLOT_W / CELL + 2)
#define NODES_Y (PLOT_H / CELL + 2)

typedef struct {
	const equation_t *e;
	map_t m;
	int points;
} field_t;

static ff field_at(field_t *f, int px, int py)
{
	f->points++;
	expr_y = unmap_y(&f->m, py);
	return expr_eval(&f->e->code, unmap_x(&f->m, px));
}

/* Where the value is zero between two pixels in a row or column, with values a and b of opposite
   signs: by false position; x and y are in 1/INK of a pixel. false if it's a pole, which the values
   increase towards from both sides. */
static bool crossing(field_t *f, int x1, int y1, ff a, int x2, int y2, ff b, int *x, int *y)
{
	ff p = ff_abs(a), q = ff_abs(b);
	ff small = ff_lt(p, q) ? p : q, large = ff_lt(p, q) ? q : p, enough = ff_mul(small, ff_of(0.5f));
	ff ta = 0, tb = FF_ONE, t = 0;          /* from (x1, y1) to (x2, y2) */
	ff ox = unmap_x(&f->m, x1), oy = unmap_y(&f->m, y1);
	ff dx = ff_mul(ff_from_int(x2 - x1), f->m.dx), dy = ff_mul(ff_from_int(y1 - y2), f->m.dy);
	bool found = false;
	for (int i = 0; i < 6 && !found; i++) {
		t = ff_add(ta, ff_mul(ff_div(a, ff_sub(a, b)), ff_sub(tb, ta)));
		expr_y = ff_add(oy, ff_mul(t, dy));
		ff v = expr_eval(&f->e->code, ff_add(ox, ff_mul(t, dx)));
		f->points++;
		if (!ff_finite(v))
			return false;
		found = !ff_lt(enough, ff_abs(v));
		if ((v ^ a) & FF_SIGN) {
			tb = t;
			b = v;
		}
		else {
			ta = t;
			a = v;
		}
	}
	*x = x1 * INK + ff_to_int_clamp(ff_mul(t, ff_from_int((x2 - x1) * INK)), -2 * CELL * INK, 2 * CELL * INK);
	*y = y1 * INK + ff_to_int_clamp(ff_mul(t, ff_from_int((y2 - y1) * INK)), -2 * CELL * INK, 2 * CELL * INK);
	/* a zero at one of the ends, but for rounding errors */
	return found || ff_lt(small, ff_mul(large, ff_of(1e-4f)));
}

/* Tints the pixels of a cell where the value, interpolated, has the sign wanted */
#define TINT 6         /* of 32, for the regions of inequalities */
#define FILL 9         /* for areas */

static void shade(int x, int y, int size, const ff c[4], bool negative, bool all, uint16_t color)
{
	int v[4] = {0};
	if (!all) {
		/* the corners as integers up to 1024 */
		ff m = 0;
		for (int i = 0; i < 4; i++)
			if (ff_lt(m, ff_abs(c[i])))
				m = ff_abs(c[i]);
		for (int i = 0; i < 4; i++)
			v[i] = ff_to_int_clamp(ff_mul(ff_div(c[i], m), ff_of(1024.0f)), -1024, 1024);
	}
	for (int j = 0; j < size && y + j < PLOT_H; j++) {
		uint16_t *row = gint_vram + (y + j) * SCREEN_W;
		int l = v[0] * (size - j) + v[2] * j, r = v[1] * (size - j) + v[3] * j;
		for (int i = 0; i < size && x + i < plot_w; i++) {
			int s = l * (size - i) + r * i;
			if (all || (negative ? s < 0 : s > 0))
				row[x + i] = ink_mix(row[x + i], color, TINT);
		}
	}
}

static int relation(const view_t *v, const equation_t *e, bool fine)
{
	static ff node[NODES_Y][NODES_X];
	field_t f = {e, map_of(v), 0};
	int size = fine ? CELL : 2 * CELL;
	int nx = (plot_w - 1) / size + 2, ny = (PLOT_H - 1) / size + 2;
	uint16_t color = palette[e->color];
	bool region = e->rel != R_EQUAL, negative = e->rel == R_LESS || e->rel == R_LESS_EQUAL;
	bool strict = e->rel == R_LESS || e->rel == R_GREATER;

	for (int j = 0; j < ny; j++)
		for (int i = 0; i < nx; i++)
			node[j][i] = field_at(&f, i * size, j * size);
	for (int j = 0; j < ny - 1; j++)
		for (int i = 0; i < nx - 1; i++) {
			/* corners: top left, top right, bottom left, bottom right */
			ff c[4] = {node[j][i], node[j][i + 1], node[j + 1][i], node[j + 1][i + 1]};
			int x = i * size, y = j * size, neg = 0;
			if (!ff_finite(c[0]) || !ff_finite(c[1]) || !ff_finite(c[2]) || !ff_finite(c[3]))
				continue;
			for (int k = 0; k < 4; k++)
				neg |= (ff_lt(c[k], 0) ? 1 : 0) << k;
			if (region && (neg == 0 || neg == 15) && (neg == 15) == negative)
				shade(x, y, size, c, negative, true, color);
			if (neg == 0 || neg == 15)
				continue;
			if (region)
				shade(x, y, size, c, negative, false, color);
			/* the crossings on the four sides, joined in pairs */
			static const unsigned char side[4][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}};
			int px[4], py[4], n = 0;
			for (int k = 0; k < 4; k++) {
				int a = side[k][0], b = side[k][1];
				if (((neg >> a) & 1) == ((neg >> b) & 1))
					continue;
				if (crossing(&f, x + (a & 1) * size, y + (a >> 1) * size, c[a],
						x + (b & 1) * size, y + (b >> 1) * size, c[b], &px[n], &py[n]))
					n++;
			}
			for (int k = 0; k + 1 < n; k += 2)
				line(px[k], py[k], px[k + 1], py[k + 1], e->width, strict);
		}
	return f.points;
}

/* ---- Slope fields ---- */

static ff slope(field_t *f, ff x, ff y)
{
	f->points++;
	expr_y = y;
	return expr_eval(&f->e->code, x);
}

/* One direction of the solution, by Runge-Kutta steps of a pixel or less */
static void solve(field_t *f, ff x, ff y, int dir, int width)
{
	const map_t *m = &f->m;
	int px = map_x(m, x), py = map_y(m, y);
	ff half = ff_of(0.5f);
	while (dir > 0 ? px < (plot_w + 2) * INK : px > -3 * INK) {
		/* on to the next column, in several steps where it's steep */
		ff k = slope(f, x, y);
		if (!ff_finite(k))
			return;
		ff rise = ff_abs(ff_mul(ff_mul(k, m->dx), m->sy));
		int steps = 1 + ff_to_int_clamp(ff_mul(rise, ff_of(0.25f)), 0, 24);
		ff h = ff_div(dir > 0 ? m->dx : ff_neg(m->dx), ff_from_int(steps)), h2 = ff_mul(h, half);
		for (int i = 0; i < steps; i++) {
			ff k1 = slope(f, x, y);
			ff k2 = slope(f, ff_add(x, h2), ff_add(y, ff_mul(h2, k1)));
			ff k3 = slope(f, ff_add(x, h2), ff_add(y, ff_mul(h2, k2)));
			ff k4 = slope(f, ff_add(x, h), ff_add(y, ff_mul(h, k3)));
			ff mean = ff_mul(ff_add(ff_add(k1, k4), ff_mul(ff_add(k2, k3), ff_of(2.0f))), ff_of(1 / 6.0f));
			ff step = ff_mul(h, mean);
			if (!ff_finite(step))
				return;
			/* turned vertical (a circle's side): the solution ends here */
			if (((k1 ^ k4) & FF_SIGN) && ff_lt(ff_of(4.0f), ff_abs(ff_mul(ff_mul(h, k1), m->sy))))
				return;
			x = ff_add(x, h);
			y = ff_add(y, step);
			int qx = map_x(m, x), qy = map_y(m, y);
			if (qy < -PLOT_H * INK || qy > 2 * PLOT_H * INK || abs(qy - py) > PLOT_H * INK)
				return;
			trail(px, py, qx, qy, width);
			px = qx;
			py = qy;
		}
	}
}

static int solution(const view_t *v, const equation_t *e, double x, double y, int width)
{
	field_t f = {e, map_of(v), 0};
	/* from outside the window the way in may be long */
	if (x < v->xmin - (v->xmax - v->xmin) * 4 || x > v->xmax + (v->xmax - v->xmin) * 4)
		return 0;
	if (x < v->xmax)
		solve(&f, ff_of((float)x), ff_of((float)y), 1, width);
	if (x > v->xmin)
		solve(&f, ff_of((float)x), ff_of((float)y), -1, width);
	trail_end();
	ink_flush(palette[e->color]);
	return f.points;
}

void plot_solution(const view_t *v, const equation_t *e, double x, double y, int width)
{
	solution(v, e, x, y, width);
}

static int slopes(const view_t *v, const equation_t *e)
{
	enum { GAP = 18, LENGTH = 12 };
	field_t f = {e, map_of(v), 0};
	uint16_t color = palette[e->color];
	ff aspect = ff_mul(f.m.dx, f.m.sy);
	for (int py = GAP / 2; py < PLOT_H; py += GAP)
		for (int px = GAP / 2; px < plot_w; px += GAP) {
			ff s = ff_mul(slope(&f, unmap_x(&f.m, px), unmap_y(&f.m, py)), aspect);
			if (!ff_finite(s))
				continue;
			/* LENGTH pixels in the direction (1, s) */
			ff l = ff_div(ff_of(LENGTH / 2.0f), ff_sqrt(ff_add(FF_ONE, ff_mul(s, s))));
			l = ff_mul(l, ff_of(INK));
			int dx = ff_to_int_clamp(l, 0, LENGTH * INK), dy = ff_to_int_clamp(ff_mul(l, s), -LENGTH * INK, LENGTH * INK);
			line(px * INK - dx, py * INK + dy, px * INK + dx, py * INK - dy, 1, false);
		}
	ink_flush(color);
	double x, y;
	if (eq_start(e, &x, &y)) {
		int cx = px_of(v, x), cy = py_of(v, y);
		f.points += solution(v, e, x, y, e->width);
		ink_disc(cx * INK, cy * INK, 6 * INK);
		ink_flush(color);
	}
	return f.points;
}

/* ---- Everything ---- */

bool plot_has_relations(void)
{
	for (int i = 0; i < NEQ; i++)
		if (eqs[i].on && eqs[i].ok && eqs[i].kind == K_RELATION)
			return true;
	return false;
}

int legend_lines(void)
{
	int n = 0;
	for (int i = 0; i < NEQ; i++)
		n += eqs[i].on && eqs[i].ok;
	for (int i = 0; i < NPLOTS; i++)
		n += splot_shown(&splots[i]);
	return show_legend ? n : 0;
}

static void legend_line(int y, const char *label, uint16_t color)
{
	int w = strlen(label) * CHAR_W;
	drect(4, y - 1, 4 + 18 + w + 4, y + LINE_H - 2, C_WHITE);
	drect(6, y + 4, 18, y + 8, color);
	draw_text(22, y, color, label);
}

static void legend(void)
{
	int y = 13, fit = (plot_w - 40) / 8;        /* the redraw time is above */
	if (fit > 34)
		fit = 34;
	for (int i = 0; i < NEQ; i++) {
		equation_t *e = &eqs[i];
		if (!e->on || !e->ok)
			continue;
		char buf[TEXT_MAX + 8];
		if (e->kind == K_FUNCTION)
			sprintf(buf, "Y%d=%s", i + 1, e->text + (strncmp(e->text, "y=", 2) ? 0 : 2));
		else
			strcpy(buf, e->text);
		if ((int)strlen(buf) > fit)
			strcpy(buf + fit - 2, "..");
		legend_line(y, buf, palette[e->color]);
		y += LINE_H;
	}
	for (int i = 0; i < NPLOTS; i++)
		if (splot_shown(&splots[i])) {
			char buf[20];
			splot_label(buf, i);
			legend_line(y, buf, palette[splots[i].color]);
			y += LINE_H;
		}
}

void plot_render(const view_t *v, timing_t *t, bool fine)
{
	/* regions and fields first, so that they don't hide the curves */
	static const unsigned char order[] = {K_RELATION, K_SLOPES, K_FUNCTION, K_POLAR, K_PARAMETRIC};
	uint32_t t0 = prof_now();
	dclear(C_WHITE);
	grid_and_axes(v);
	columns(v);
	uint32_t t1 = prof_now();
	t->grid_us = prof_us(t0, t1);
	t->points = 0;
	for (int i = 0; i < NEQ; i++)
		t->eq_us[i] = 0;
	splots_draw(v, true);
	uint32_t ts = prof_now();
	t->stat_us = prof_us(t1, ts);
	t1 = ts;
	for (unsigned k = 0; k < sizeof order; k++)
		for (int i = 0; i < NEQ; i++) {
			const equation_t *e = &eqs[i];
			if (!e->on || !e->ok || e->kind != order[k])
				continue;
			for (expr_member = 0; expr_member < e->members; expr_member++)
				t->points += e->kind == K_FUNCTION ? function(v, e) : e->kind == K_RELATION ? relation(v, e, fine) :
					e->kind == K_SLOPES ? slopes(v, e) : path(v, e);
			ink_flush(palette[e->color]);
			expr_member = 0;
			uint32_t t2 = prof_now();
			t->eq_us[i] = prof_us(t1, t2);
			t1 = t2;
		}
	splots_draw(v, false);
	t->stat_us += prof_us(t1, prof_now());
	if (show_legend)
		legend();
	t->plot_us = prof_us(t0, prof_now());
}

/* ---- For the overlay ---- */

void dotted_column(int x, uint16_t color)
{
	if (x >= 0 && x < plot_w)
		for (int y = 0; y < PLOT_H; y += 3)
			gint_vram[y * SCREEN_W + x] = color;
}

void plot_fill(const view_t *v, const equation_t *f, int fm, const equation_t *g, int gm, double from, double to)
{
	uint16_t color = palette[f->color];
	map_t m = map_of(v);
	int a = px_of(v, fmin(from, to)), b = px_of(v, fmax(from, to));
	if (a < 0)
		a = 0;
	for (int x = a; x < b && x < plot_w; x++) {
		expr_member = fm;
		ff p = expr_eval(&f->code, plot_xs[x]), q = 0;
		if (g) {
			expr_member = gm;
			q = expr_eval(&g->code, plot_xs[x]);
		}
		if (!ff_finite(p) || !ff_finite(q))
			continue;
		/* the edges, half a pixel up: from the top of the first row */
		int y1 = map_y(&m, p) + INK / 2, y2 = map_y(&m, q) + INK / 2;
		if (y1 > y2) {
			int t = y1;
			y1 = y2;
			y2 = t;
		}
		if (y1 < 0)
			y1 = 0;
		if (y2 > PLOT_H * INK)
			y2 = PLOT_H * INK;
		for (int y = y1 / INK; y * INK < y2; y++) {
			/* how much of the pixel is between them */
			int top = y * INK > y1 ? y * INK : y1, end = (y + 1) * INK < y2 ? (y + 1) * INK : y2;
			uint16_t *d = &gint_vram[y * SCREEN_W + x];
			*d = ink_mix(*d, color, FILL * (end - top) / INK);
		}
	}
	expr_member = 0;
}

/* Cut at a frame around the window, so that the slope stays right however far the ends are */
void plot_segment(const view_t *v, double x1, double y1, double x2, double y2, int width)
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
		ink_line(ink_x(v, x1 + a * (x2 - x1)), ink_y(v, y1 + a * (y2 - y1)),
			ink_x(v, x1 + b * (x2 - x1)), ink_y(v, y1 + b * (y2 - y1)), width, false);
}
