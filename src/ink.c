// Smooth lines: see ink.h. A pixel's coverage is how far its centre is inside the line's edge,
// from half a pixel outside (0) to half a pixel inside (32).

#include "ink.h"
#include "view.h"
#include <stdlib.h>

extern uint16_t *gint_vram;

static uint8_t mask[PLOT_H][PLOT_W] __attribute__((aligned(4)));
/* A bit for every 4 pixels of a row where there may be any, from the lowest one */
static uint32_t dirty[PLOT_H][(PLOT_W / 4 + 31) / 32];

/* Square roots, in INK units: root[d2 / 4] */
#define REACH (4 * INK)                 /* no line or disc reaches further than this from its middle */
static uint8_t root[REACH * REACH / 4 + 1];

static void roots(void)
{
	int r = 0;
	for (int i = 0; i <= REACH * REACH / 4; i++) {
		while ((r + 1) * (r + 1) <= 4 * i + 2)
			r++;
		root[i] = r;
	}
}

static inline void put(int x, int y, int a)
{
	uint8_t *m = &mask[y][x];
	if (a > INK)
		a = INK;
	if (a > *m) {
		*m = a;
		dirty[y][x >> 7] |= 1u << (x >> 2 & 31);
	}
}

/* To 1% or so */
static int approx_sqrt(uint32_t n)
{
	int k = 0;
	while (n >> k > REACH * REACH)
		k += 2;
	return root[n >> k >> 2] << (k >> 1);
}

/* For a slope of s / 32: the cosine of the angle, and 1 / cosine, times 256 */
#define SLOPES 48
static const uint16_t cosine[SLOPES + 1] = {
	256, 256, 256, 255, 254, 253, 252, 250, 248, 246, 244, 242, 240, 237, 235, 232,
	229, 226, 223, 220, 217, 214, 211, 208, 205, 202, 199, 196, 193, 190, 187, 184,
	181, 178, 175, 173, 170, 167, 165, 162, 160, 158, 155, 153, 151, 148, 146, 144,
	142,
};
static const uint16_t secant[SLOPES + 1] = {
	256, 257, 257, 258, 258, 260, 261, 263, 264, 266, 269, 271, 274, 277, 280, 283,
	287, 290, 294, 298, 302, 307, 311, 316, 320, 325, 330, 335, 341, 346, 351, 357,
	363, 368, 374, 380, 386, 392, 398, 404, 410, 417, 423, 429, 436, 442, 449, 455,
	462,
};

/* From half the thickness to where the coverage ends. The thinnest lines are a little thicker than
   they say, or they would be pale. */
static inline int reach(int width)
{
	return width * (INK / 2) + INK / 2 + (width == 1 ? 3 : 0);
}

/* The pixels nearer than r to the segment. It is followed along its longer axis; u is that one, v
   the other. */
static void capsule(int x1, int y1, int x2, int y2, int r, bool dashed)
{
	if (!root[REACH])
		roots();
	bool steep = abs(y2 - y1) > abs(x2 - x1);
	int u1 = steep ? y1 : x1, v1 = steep ? x1 : y1, u2 = steep ? y2 : x2, v2 = steep ? x2 : y2;
	if (u1 > u2) {
		int t = u1; u1 = u2; u2 = t;
		t = v1; v1 = v2; v2 = t;
	}
	int du = u2 - u1, dv = v2 - v1, ulast = steep ? PLOT_H : plot_w, vlast = steep ? plot_w : PLOT_H;
	int vmin = (dv < 0 ? v2 : v1) - r, vmax = (dv < 0 ? v1 : v2) + r;
	if (vmax < 0 || vmin >= vlast * INK)
		return;
	uint32_t len2 = du * du + dv * dv;
	int len = approx_sqrt(len2);
	int inverse = len2 ? (1 << 20) / len : 0;
	int slope = du ? dv * 65536 / du : 0;
	int side = r * secant[(abs(slope) >> 11) + 1] >> 8;     /* half the line's extent along v */

	int a = (u1 - r + INK - 1) >> 5, b = (u2 + r) >> 5;
	a = a < 0 ? 0 : a;
	b = b >= ulast ? ulast - 1 : b;
	/* the middle of the line in row or column p, with 16 more bits */
	int64_t start = (int64_t)(a * INK - u1) * slope;
	int vc = v1 + (int)(start >> 16), frac = start & 0xffff;
	for (int p = a; p <= b; p++, frac += (slope & 0x7ff) << 5, vc += (slope >> 11) + (frac >> 16), frac &= 0xffff) {
		if (dashed && (p & 7) > 4)
			continue;
		int lo = vc - side, hi = vc + side;
		if (lo < vmin) lo = vmin;
		if (hi > vmax) hi = vmax;
		lo = (lo + INK - 1) >> 5;
		hi >>= 5;
		if (lo < 0) lo = 0;
		if (hi >= vlast) hi = vlast - 1;
		int pu = p * INK - u1, pv = lo * INK - v1;
		int along = pu * du + pv * dv, across = pv * du - pu * dv;
		for (int q = lo; q <= hi; q++, pv += INK, along += INK * dv, across += INK * du) {
			int d;
			if (along >= 0 && (uint32_t)along <= len2 && len2)
				d = abs(across) * inverse >> 20;
			else {
				/* beyond an end: the distance from it */
				int eu = along < 0 ? pu : pu - du, ev = along < 0 ? pv : pv - dv;
				uint32_t d2 = eu * eu + ev * ev;
				if (d2 >= (uint32_t)(r * r))
					continue;
				d = root[d2 >> 2];
			}
			if (d < r) {
				if (steep)
					put(q, p, r - d);
				else
					put(p, q, r - d);
			}
		}
	}
}

void ink_line(int x1, int y1, int x2, int y2, int width, bool dashed)
{
	capsule(x1, y1, x2, y2, reach(width), dashed);
}

void ink_disc(int x, int y, int diameter)
{
	capsule(x, y, x, y, diameter / 2 + INK / 2, false);
}

/* A curve is mostly nearly straight from one column to the next. There the distance from it follows
   from the distance along the column, or along the row where it's steep, and the slope: that is a
   few pixels for every step along it, where capsule() goes over its whole surroundings. */

/* Column x, where the curve passes at y with a slope of s / 32 */
static inline void column(int x, int y, int s, int r)
{
	int c = cosine[s], end = r * secant[s] >> 8;
	int lo = (y - end + INK - 1) >> 5, hi = (y + end) >> 5;
	if (lo < 0) lo = 0;
	if (hi >= PLOT_H) hi = PLOT_H - 1;
	for (int q = lo, d = (lo * INK - y) * c; q <= hi; q++, d += INK * c) {
		int a = r - (abs(d) >> 8);
		if (a > 0)
			put(x, q, a);
	}
}

/* The rows from y1 to y2, between columns x and x + 1 */
static void rows(int x, int y1, int y2, int r)
{
	int dy = y2 - y1, up = dy < 0;
	if (up) {
		int t = y1; y1 = y2; y2 = t;
		dy = -dy;
	}
	int a = (y1 + INK - 1) >> 5, b = (y2 - 1) >> 5;
	if (a < 0) a = 0;
	if (b >= PLOT_H) b = PLOT_H - 1;
	if (a > b)
		return;
	int step = (INK * INK << 16) / dy;      /* along x for a row, with 16 more bits */
	int s = (step + 0x8000) >> 16, c = cosine[s], end = r * secant[s] >> 8;
	int at = (a * INK - y1) * (step >> 5);
	int xc = up ? (x + 1) * INK * 65536 - at : x * INK * 65536 + at;
	if (up)
		step = -step;

	/* All the pixels are in a few columns: which ones, and their bits in dirty[] */
	int first = (x * INK - end) >> 5, last = ((x + 1) * INK + end + INK - 1) >> 5, most = 2 * end / INK + 1;
	bool cut = first < 0 || last >= plot_w;
	if (first < 0) first = 0;
	if (last >= plot_w) last = plot_w - 1;
	uint32_t bits[2] = {0, 0}, *mark = &dirty[a][first >> 7];
	for (int k = first >> 2; k <= last >> 2; k++)
		bits[(k >> 5) - (first >> 7)] |= 1u << (k & 31);

	uint8_t *line = mask[a];
	int full = INK * c;                     /* a pixel, as a distance from the line times 256 */
	for (int n = b - a; n >= 0; n--, xc += step, line += PLOT_W, mark += sizeof dirty[0] / 4) {
		int m = xc >> 16, q = (m - end + INK - 1) >> 5, d = (q * INK - m) * c, k = most;
		mark[0] |= bits[0];
		if (bits[1])
			mark[1] |= bits[1];
		if (cut) {
			for (; k && q < 0; k--, q++)
				d += full;
			if (k > plot_w - q)
				k = plot_w - q;
			if (k <= 0)
				continue;
		}
		uint8_t *p = line + q;
		do {
			int v = r - (abs(d) >> 8);
			if (v > INK)
				v = INK;
			if (v > *p)
				*p = v;
			p++;
			d += full;
		} while (--k);
	}
}

/* Whether the two segments with heights d1 and d2 meet at so small an angle that the edges, r from
   the middle, are less than 1/3 of a pixel from those of a straight line */
static inline bool straight(int d1, int d2, int r)
{
	int d = abs(d1) < abs(d2) ? d1 : d2;
	/* (steeper than 16 pixels a column, they always do if they go the same way) */
	return (d1 ^ d2) >= 0 && abs(d) >= 16 * INK ? true : abs(d2 - d1) * r * 3 < INK * INK + d * d;
}

void ink_curve(const int *y, const bool *joined, int n, int width)
{
	enum { NONE, STRAIGHT, SHARP };
	int r = reach(width), last = NONE, d1 = 0;      /* the bend at column i, the height before it */
	bool round = false;                             /* the last column has a round end */
	if (!root[REACH])
		roots();
	for (int i = 0; i < n; i++) {
		if (y[i] == INK_NONE) {
			last = NONE;
			continue;
		}
		bool before = joined[i], after = i + 1 < n && joined[i + 1];
		int d2 = after ? y[i + 1] - y[i] : 0;
		int bend = before && after && straight(d1, d2, r) ? STRAIGHT : SHARP;
		int s = abs(d1 + d2) >> 1;
		/* the segment before this column, if it's steep and straight at both ends */
		bool ended = false;
		if (before) {
			bool sharp = last == SHARP || bend == SHARP;
			if (sharp && abs(d1) < 6 * INK)
				capsule((i - 1) * INK, y[i - 1], i * INK, y[i], r, false);
			else if (abs(d1) > INK)
				rows(i - 1, y[i - 1], y[i], r);
			if (sharp && abs(d1) >= 6 * INK) {
				/* the round ends */
				if (last == SHARP && !round)
					capsule((i - 1) * INK, y[i - 1], (i - 1) * INK, y[i - 1], r, false);
				if (bend == SHARP)
					capsule(i * INK, y[i], i * INK, y[i], r, false);
				ended = bend == SHARP;
			}
		}
		if (bend == STRAIGHT && s <= SLOPES)
			column(i, y[i], s, r);
		else if (!before && !after)
			capsule(i * INK, y[i], i * INK, y[i], r, false);
		round = ended;
		last = bend;
		d1 = d2;
	}
}

void ink_flush(uint16_t color)
{
	uint32_t part[INK + 1], spread = ink_spread(color);
	uint16_t on_white[INK + 1];             /* the most frequent background */
	for (int a = 0; a <= INK; a++) {
		part[a] = spread * a + INK_ROUND;
		on_white[a] = ink_mix(0xffff, color, a);
	}
	for (int y = 0; y < PLOT_H; y++)
		for (unsigned k = 0; k < sizeof dirty[0] / 4; k++) {
			uint32_t bits = dirty[y][k];
			if (!bits)
				continue;
			dirty[y][k] = 0;
			uint32_t *four = (uint32_t *)&mask[y][k * 128];
			uint16_t *p = gint_vram + y * SCREEN_W + k * 128;
			for (; bits; bits >>= 1, four++, p += 4) {
				while (!(bits & 15)) {
					bits >>= 4;
					four += 4;
					p += 16;
				}
				if (!(bits & 1))
					continue;
				if (!*four)
					continue;
				const uint8_t *m = (const uint8_t *)four;
				for (int j = 0; j < 4; j++) {
					int a = m[j];
					if (!a)
						continue;
					uint32_t d = p[j];
					if (d == 0xffff)
						p[j] = on_white[a];
					else {
						uint32_t e = ((d | d << 16) & INK_FIELDS) * (INK - a) + part[a];
						e = e >> 5 & INK_FIELDS;
						p[j] = e | e >> 16;
					}
				}
				*four = 0;
			}
		}
}
