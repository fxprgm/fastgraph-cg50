#include "data.h"
#include "input.h"
#include "num.h"
#include "stat.h"
#include "statplot.h"
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_H 20
#define C_HINT C_RGB(20, 22, 28)

static bool changed;            /* the data, since they were saved */
static const char *notice;      /* about the file, shown until the next key */

/* ---- The file ---- */

#define DATA_FILE "/FastGraph.csv"

/* One value: up to a comma, semicolon, tab or the end of the line. NAN if there is no number. */
static double read_value(const char **p)
{
	char b[40];
	int n = 0;
	while (**p && !strchr(",;\t\r\n", **p)) {
		if (**p != ' ' && **p != '"' && n < 39)
			b[n++] = **p;
		++*p;
	}
	b[n] = 0;
	char *end;
	double x = strtod(b, &end);
	return n && !*end && isfinite(x) ? x : NAN;
}

static int do_load(void)
{
	FILE *f = fopen(DATA_FILE, "r");
	if (!f)
		return -1;
	static char line[400];
	int row = 0;
	bool first = true;
	while (fgets(line, sizeof line, f)) {
		double x[LISTS];
		int l = 0, numbers = 0;
		const char *p = line;
		for (int i = 0; i < LISTS; i++)
			x[i] = NAN;
		for (; l < LISTS; l++) {
			x[l] = read_value(&p);
			numbers += !isnan(x[l]);
			if (!*p || strchr("\r\n", *p))
				break;
			p++;
		}
		/* the names of the columns */
		if (first && !numbers) {
			first = false;
			continue;
		}
		first = false;
		if (row == ROWS) {
			if (numbers)
				notice = "Only the first 200 rows of the file fit";
			break;
		}
		for (int i = 0; i < LISTS; i++) {
			lists[i][row] = x[i];
			if (!isnan(x[i]))
				list_len[i] = row + 1;
		}
		row++;
	}
	fclose(f);
	return 0;
}

static int do_save(void)
{
	FILE *f = fopen(DATA_FILE, "w");
	if (!f)
		return -1;
	int rows = 0;
	for (int i = 0; i < LISTS; i++)
		rows = list_len[i] > rows ? list_len[i] : rows;
	fprintf(f, "L1,L2,L3,L4,L5,L6\n");
	bool ok = true;
	for (int r = 0; r < rows; r++) {
		char line[LISTS * 26], *p = line;
		for (int i = 0; i < LISTS; i++) {
			if (i)
				*p++ = ',';
			if (r < list_len[i] && !isnan(lists[i][r])) {
				fmt_sig(p, lists[i][r], 15);
				p += strlen(p);
			}
		}
		strcpy(p, "\n");
		ok &= fputs(line, f) >= 0;
	}
	return fclose(f) || !ok ? -1 : 0;
}

void data_load(void)
{
	gint_world_switch(GINT_CALL(do_load));
}

void data_save(void)
{
	if (changed && gint_world_switch(GINT_CALL(do_save)) < 0)
		notice = "The data couldn't be saved";
	changed = false;
}

/* getkey, but the data are saved before MENU leaves FastGraph: it may not come back */
static key_event_t data_key(int options)
{
	for (;;) {
		key_event_t ev = getkey_opt(options & ~GETKEY_MENU, NULL);
		if (ev.key != KEY_MENU)
			return ev;
		data_save();
		gint_osmenu();
		dupdate();
	}
}

/* ---- What is shared by the screens ---- */

static void title(const char *left, const char *right)
{
	dclear(C_WHITE);
	drect(0, 0, SCREEN_W - 1, TITLE_H - 1, C_TITLE);
	draw_text(8, 4, C_WHITE, left);
	draw_text_align(SCREEN_W - 8, 4, C_HINT, DTEXT_RIGHT, right);
}

static const char *const list_names[LISTS] = {"L1", "L2", "L3", "L4", "L5", "L6"};

/* "< L1 >": a choice made with the arrows; chosen: the one they work on now */
static void field(int y, const char *name, const char *value, bool chosen)
{
	if (chosen)
		drect(0, y - 2, SCREEN_W - 1, y + 13, C_SELECT);
	draw_text(8, y, C_GREYTXT, name);
	if (chosen)
		draw_text(88, y, C_TITLE, "<");
	draw_text(104, y, C_BLACK, value);
	if (chosen)
		draw_text(104 + strlen(value) * CHAR_W + 8, y, C_TITLE, ">");
}

/* The next list, or for frequencies also none (-1) */
static int step_list(int l, int dir, bool none)
{
	int n = LISTS + none;
	return (l + none + dir + n) % n - none;
}

static const char *freq_name(int lf)
{
	return lf < 0 ? "1 (each row once)" : list_names[lf];
}

/* The plots are about to be drawn: without the example equations, if this is the first of them */
static void plots_begin(void)
{
	if (!splots_any())
		examples_off();
}

/* Turns on a plot of these lists: one that is there already, or the first that is off, or P1 */
static void show_plot(splot_type_t type, int lx, int ly, int lf)
{
	int k = -1;
	bool xy = type == P_SCATTER || type == P_LINE;
	plots_begin();
	for (int i = NPLOTS - 1; i >= 0; i--) {
		const splot_t *p = &splots[i];
		if (p->lx == lx && splot_xy(p) == xy && (xy ? p->ly == ly : p->type == type && p->lf == lf))
			k = i;
	}
	for (int i = 0; i < NPLOTS && k < 0; i++)
		if (!splots[i].on)
			k = i;
	if (k < 0)
		k = 0;
	splot_t *p = &splots[k];
	if (!xy || !splot_xy(p) || p->lx != lx || p->ly != ly) {
		p->type = type;
		p->lx = lx;
		p->ly = xy ? ly : p->ly;
		p->lf = xy ? -1 : lf;
		p->width = 0;
	}
	p->on = true;
}

/* ---- Plots ---- */

/* The bins of a histogram: 1 automatic, or typed */
static const char *bins_menu(splot_t *p)
{
	static const menu_item_t items[] = {
		{"Automatic bins", NULL, -1, 0}, {"Bin width...", NULL, -1, 0}, {"First bin at...", NULL, -1, 0},
	};
	bins_t b;
	splot_t to = *p;
	double x;
	int k = popup(1, items, 3);
	if (k < 0)
		return NULL;
	if (k == 0) {
		p->width = p->start = 0;
		return NULL;
	}
	if (!stat_bins(&b, p->lx, p->lf, p->start, p->width))
		return "No data for bins";
	to.start = b.start;
	to.width = b.width;
	if (!prompt(k == 1 ? "Bin width =" : "First bin at", NULL, &x))
		return NULL;
	if (k == 1) {
		if (!(x > 0))
			return "The width must be above 0";
		to.width = x;
		/* bins start at a multiple of their width, unless told otherwise */
		if (!p->width)
			to.start = 0;
	}
	else
		to.start = x;
	if (!stat_bins(&b, to.lx, to.lf, to.start, to.width))
		return "Too many bins";
	*p = to;
	return NULL;
}

/* Returns S_GRAPH_FIT, or S_DATA for back to the table */
static screen_t plots_screen(void)
{
	enum { Y0 = 28, H = 48 };
	static int sel;
	const char *msg = NULL;
	for (;;) {
		title("Statistics plots", "F6: graph");
		for (int i = 0; i < NPLOTS; i++) {
			splot_t *p = &splots[i];
			int y = Y0 + i * H;
			uint16_t color = palette[p->color], ink = p->on ? C_BLACK : C_GREYTXT;
			if (i == sel)
				drect(0, y - 4, SCREEN_W - 1, y + H - 6, C_SELECT);
			if (p->on)
				drect(6, y + 1, 20, y + 15, color);
			else
				drect_border(6, y + 1, 20, y + 15, C_NONE, 2, color);
			draw_textf(28, y + 2, ink, "P%d  %s", i + 1, splot_names[p->type]);
			bool xy = splot_xy(p);
			if (xy)
				draw_textf(180, y + 2, ink, "x: %s   y: %s", list_names[p->lx], list_names[p->ly]);
			else
				draw_textf(180, y + 2, ink, "x: %s   freq: %s", list_names[p->lx], p->lf < 0 ? "1" : list_names[p->lf]);
			/* the second line: how many points, or bins */
			int skipped = 0, n = stat_collect(p->lx, xy ? p->ly : -1, xy ? -1 : p->lf, &skipped);
			bins_t b;
			char a[24], c[24];
			if (n < 0)
				draw_text(60, y + 20, C_RED, "A frequency is negative");
			else if (!n)
				draw_text(60, y + 20, p->on ? C_RED : C_GREYTXT, "No data");
			else if (p->type == P_HISTOGRAM) {
				if (!stat_bins(&b, p->lx, p->lf, p->start, p->width))
					draw_text(60, y + 20, C_RED, "Too many bins (EXE: change)");
				else {
					fmt_sig(a, b.width, 5);
					fmt_sig(c, b.start, 5);
					draw_textf(60, y + 20, C_GREYTXT, "%d bins of %s from %s (EXE: change)", b.n, a, c);
				}
			}
			else if (skipped)
				draw_textf(60, y + 20, C_GREYTXT, "%d points; %d rows incomplete", n, skipped);
			else
				draw_textf(60, y + 20, C_GREYTXT, xy ? "%d points" : "%d values", n);
		}
		if (msg)
			draw_text(8, PLOT_H - 18, C_RED, msg);
		msg = NULL;
		splot_t *p = &splots[sel];
		const char *const keys[6] = {"COLOR", "TYPE", "ON/OFF", "X LIST", splot_xy(p) ? "Y LIST" : "FREQ", "DRAW"};
		fkey_bar(keys);
		dupdate();

		key_event_t ev = data_key(GETKEY_DEFAULT);
		int dir = ev.shift ? -1 : 1;
		switch (ev.key) {
		case KEY_UP:
			sel = (sel + NPLOTS - 1) % NPLOTS;
			break;
		case KEY_DOWN:
			sel = (sel + 1) % NPLOTS;
			break;
		case KEY_F1:
			p->color = (p->color + dir + NCOLORS) % NCOLORS;
			break;
		case KEY_F2: {
			menu_item_t items[P_TYPES];
			for (int i = 0; i < P_TYPES; i++)
				items[i] = (menu_item_t){splot_names[i], NULL, -1, C_BLACK};
			int k = popup(1, items, P_TYPES);
			if (k >= 0) {
				p->type = k;
				plots_begin();
				p->on = true;
			}
			break;
		}
		case KEY_F3:
			if (!p->on)
				plots_begin();
			p->on = !p->on;
			break;
		case KEY_F4:
			p->lx = step_list(p->lx, dir, false);
			p->width = 0;
			break;
		case KEY_F5:
			if (splot_xy(p))
				p->ly = step_list(p->ly, dir, false);
			else
				p->lf = step_list(p->lf, dir, true);
			break;
		case KEY_EXE:
			if (p->type == P_HISTOGRAM)
				msg = bins_menu(p);
			break;
		case KEY_F6:
			if (splots_any())
				return S_GRAPH_FIT;
			msg = "No plot with data is on";
			break;
		case KEY_EXIT:
			return S_DATA;
		}
	}
}

/* ---- Regressions ---- */

static struct {
	reg_model_t model;
	int lx, ly, lf;
	int row;                        /* where the last one was stored, with its text */
	char text[TEXT_MAX + 1];
} reg = {.ly = 1, .lf = -1, .row = -1};

/* Where an equation goes without asking: over the last regression, if that is still there, or to the
   first free row; -1 if there is none */
static int free_row(void)
{
	if (reg.row >= 0 && !strcmp(eqs[reg.row].text, reg.text))
		return reg.row;
	for (int i = 0; i < NEQ; i++)
		if (!eqs[i].text[0])
			return i;
	return -1;
}

static void store(const reg_t *g, int row)
{
	equation_t *e = &eqs[row];
	strcpy(e->text, g->text);
	strcpy(reg.text, g->text);
	reg.row = row;
	e->on = true;
	/* not in the colour of the points */
	for (int i = 0; i < NPLOTS; i++)
		if (splots[i].on && splots[i].color == e->color) {
			e->color = (e->color + 1) % NCOLORS;
			i = -1;
		}
	eqs_compile();
}

static int row_menu(int tab)
{
	menu_item_t items[NEQ];
	char text[NEQ][30];
	for (int i = 0; i < NEQ; i++) {
		snprintf(text[i], sizeof text[i], "Y%d  %s", i + 1, eqs[i].text[0] ? eqs[i].text : "free");
		if (strlen(eqs[i].text) > 25)
			strcpy(text[i] + 27, "..");
		items[i] = (menu_item_t){text[i], NULL, -1, eqs[i].text[0] ? palette[eqs[i].color] : C_GREYTXT};
	}
	return popup(tab, items, NEQ);
}

/* The differences y - f(x), into a list */
static bool residuals(const reg_t *g)
{
	menu_item_t items[LISTS];
	char text[LISTS][24];
	int to[LISTS], n = 0;
	for (int i = 0; i < LISTS; i++) {
		if (i == reg.lx || i == reg.ly || i == reg.lf)
			continue;
		sprintf(text[n], list_len[i] ? "to L%d (replace %d)" : "to L%d", i + 1, list_len[i]);
		items[n] = (menu_item_t){text[n], NULL, -1, C_BLACK};
		to[n++] = i;
	}
	int k = popup(1, items, n);
	if (k < 0)
		return false;
	double *r = lists[to[k]];
	int len = list_len[reg.lx] < list_len[reg.ly] ? list_len[reg.lx] : list_len[reg.ly];
	for (int i = 0; i < len; i++)
		r[i] = lists[reg.ly][i] - reg_value(g, lists[reg.lx][i]);
	list_len[to[k]] = len;
	changed = true;
	return true;
}

static screen_t regression_screen(void)
{
	enum { MODEL, X, Y, FREQ, FIELDS };
	static const char *const keys[6] = {"TO Y=", "RESID", "MODEL", "", "", "DRAW"};
	static int sel;
	static reg_t g;
	char msg[50] = "";
	bool compute = true;
	for (;;) {
		char b[80];
		title("Regression", "arrows: choose  F6: graph");
		sprintf(b, "%s  %s", reg_names[reg.model], reg_formulas[reg.model]);
		field(24, "Model", b, sel == MODEL);
		field(40, "x", list_names[reg.lx], sel == X);
		field(56, "y", list_names[reg.ly], sel == Y);
		field(72, "Frequency", freq_name(reg.lf), sel == FREQ);
		drect(8, 88, SCREEN_W - 9, 88, C_GREYTXT);
		fkey_bar(keys);
		if (compute) {
			/* these two take a moment */
			if (reg.model == REG_SINE || reg.model == REG_LOGISTIC) {
				draw_text(8, 94, C_GREYTXT, "Calculating...");
				dupdate();
				drect(0, 92, SCREEN_W - 1, 110, C_WHITE);
			}
			stat_regress(&g, reg.model, reg.lx, reg.ly, reg.lf);
			compute = false;
		}
		if (g.err)
			draw_text(8, 94, C_RED, g.err);
		else {
			for (int i = 0; i < g.ncoef; i++)
				draw_textf(8, 94 + i * 15, C_BLACK, "%c = %s", 'a' + i, g.ctext[i]);
			int y = 94;
			if (!isnan(g.r)) {
				fmt_sig(b, g.r, 9);
				draw_textf(228, y, C_BLACK, "r   = %s", b);
				y += 15;
			}
			fmt_sig(b, g.r2, 9);
			draw_textf(228, y, C_BLACK, "r^2 = %s", b);
			draw_textf(228, y + 15, C_GREYTXT, "n   = %d", g.n);
			if (g.skipped)
				draw_textf(228, y + 30, C_RED, "%d incomplete", g.skipped);
		}
		if (msg[0])
			draw_text(8, PLOT_H - 34, C_TITLE, msg);
		else if (!g.err) {
			/* the equation, on one or two lines */
			snprintf(b, sizeof b, "y=%.45s", g.text);
			draw_text(8, PLOT_H - 34, C_GREYTXT, b);
			if (strlen(g.text) > 45) {
				snprintf(b, sizeof b, "%.46s%s", g.text + 45, strlen(g.text) > 91 ? ".." : "");
				draw_text(8, PLOT_H - 19, C_GREYTXT, b);
			}
		}
		msg[0] = 0;
		dupdate();

		key_event_t ev = data_key(GETKEY_DEFAULT);
		int dir = ev.key == KEY_LEFT ? -1 : 1, row;
		switch (ev.key) {
		case KEY_UP:
			sel = (sel + FIELDS - 1) % FIELDS;
			break;
		case KEY_DOWN:
			sel = (sel + 1) % FIELDS;
			break;
		case KEY_LEFT:
		case KEY_RIGHT:
			if (sel == MODEL)
				reg.model = (reg.model + dir + REGS) % REGS;
			else if (sel == FREQ)
				reg.lf = step_list(reg.lf, dir, true);
			else {
				int *l = sel == X ? &reg.lx : &reg.ly;
				*l = step_list(*l, dir, false);
			}
			compute = true;
			break;
		case KEY_F1:
			if (!g.err && (row = row_menu(0)) >= 0) {
				store(&g, row);
				sprintf(msg, "Stored as Y%d", row + 1);
			}
			break;
		case KEY_F2:
			if (!g.err && residuals(&g))
				strcpy(msg, "Residuals stored: y - f(x)");
			break;
		case KEY_F3: {
			menu_item_t items[REGS];
			for (int i = 0; i < REGS; i++)
				items[i] = (menu_item_t){reg_names[i], NULL, -1, C_BLACK};
			int k = popup(2, items, REGS);
			if (k >= 0) {
				reg.model = k;
				compute = true;
			}
			break;
		}
		case KEY_F6:
		case KEY_EXE:
			if (g.err)
				break;
			/* over the points; histograms and box plots have other scales */
			for (int i = 0; i < NPLOTS; i++)
				if (!splot_xy(&splots[i]))
					splots[i].on = false;
			show_plot(P_SCATTER, reg.lx, reg.ly, -1);
			row = free_row();
			if (row < 0)
				row = row_menu(5);
			if (row < 0)
				break;
			store(&g, row);
			return S_GRAPH_FIT;
		case KEY_EXIT:
			return S_DATA;
		}
	}
}

/* ---- One variable ---- */

static screen_t onevar_screen(int start)
{
	static const char *const keys[6] = {"HISTO", "BOX", "", "", "", ""};
	static int list, lf = -1, sel;
	list = start;
	for (;;) {
		onevar_t o;
		int points;
		title("One-variable statistics", "arrows: choose");
		field(24, "x", list_names[list], sel == 0);
		field(40, "Frequency", freq_name(lf), sel == 1);
		drect(8, 57, SCREEN_W - 9, 57, C_GREYTXT);
		const char *err = stat_onevar(&o, list, lf, &points);
		if (err)
			draw_text(8, 64, C_RED, err);
		else {
			const struct { const char *name; double x; } left[] = {
				{"n", o.n}, {"mean", o.mean}, {"sum x", o.sum}, {"sum x^2", o.sum2}, {"s (n-1)", o.s}, {"sigma (n)", o.sigma},
			}, right[] = {
				{"min", o.min}, {"Q1", o.q1}, {"median", o.med}, {"Q3", o.q3}, {"max", o.max}, {"Q3-Q1", o.q3 - o.q1},
			};
			char b[32];
			for (int i = 0; i < 6; i++) {
				int y = 64 + i * 18;
				draw_text(8, y, C_GREYTXT, left[i].name);
				fmt_sig(b, left[i].x, 9);
				draw_text(88, y, C_BLACK, b);
				draw_text(228, y, C_GREYTXT, right[i].name);
				fmt_sig(b, right[i].x, 9);
				draw_text(292, y, C_BLACK, b);
			}
			if (isnan(o.med))
				draw_text(8, 180, C_GREYTXT, "Quartiles need whole frequencies");
		}
		fkey_bar(keys);
		dupdate();

		key_event_t ev = data_key(GETKEY_DEFAULT);
		int dir = ev.key == KEY_LEFT ? -1 : 1;
		switch (ev.key) {
		case KEY_UP:
		case KEY_DOWN:
			sel = !sel;
			break;
		case KEY_LEFT:
		case KEY_RIGHT:
			if (sel)
				lf = step_list(lf, dir, true);
			else
				list = step_list(list, dir, false);
			break;
		case KEY_F1:
		case KEY_F2:
			if (err || (ev.key == KEY_F2 && isnan(o.med)))
				break;
			for (int i = 0; i < NPLOTS; i++)
				splots[i].on = false;
			show_plot(ev.key == KEY_F1 ? P_HISTOGRAM : P_BOX_OUTLIERS, list, 0, lf);
			return S_GRAPH_FIT;
		case KEY_EXIT:
			return S_DATA;
		}
	}
}

/* ---- The table ---- */

static int col, row, top;

static void draw_table(void)
{
	enum { X0 = 32, W = 60, ROW = 15, Y0 = 39, SHOWN = 10 };
	static const char *const keys[6] = {"PLOTS", "REGRESS", "1-VAR", "SORT", "CLEAR", "DRAW"};
	char b[40], c[60];
	if (row < top)
		top = row;
	if (row > top + SHOWN - 1)
		top = row - SHOWN + 1;
	title("Statistics", "EXE: edit  F6: graph");
	drect(0, TITLE_H, SCREEN_W - 1, Y0 - 3, C_SELECT);
	for (int l = 0; l < LISTS; l++) {
		int x = X0 + l * W;
		drect(x, TITLE_H, x, PLOT_H - LINE_H - 2, C_SELECT);
		if (l == col)
			drect(x + 1, TITLE_H, x + W - 1, Y0 - 3, C_FKEY);
		draw_text_align(x + W / 2, TITLE_H + 2, l == col ? C_WHITE : C_BLACK, DTEXT_CENTER, list_names[l]);
	}
	for (int i = 0; i < SHOWN && top + i < ROWS; i++) {
		int r = top + i, y = Y0 + i * ROW;
		sprintf(b, "%d", r + 1);
		draw_text_align(X0 - 5, y, C_GREYTXT, DTEXT_RIGHT, b);
		for (int l = 0; l < LISTS; l++) {
			int x = X0 + l * W;
			bool here = l == col && r == row;
			if (here)
				drect_border(x + 1, y - 2, x + W - 1, y + ROW - 3, C_SELECT, 1, C_FKEY);
			if (r >= list_len[l])
				continue;
			strcpy(b, "-");
			if (!isnan(lists[l][r])) {
				/* as many digits as fit; large numbers may touch the column before */
				int fits = fabs(lists[l][r]) < 99999.5 ? 6 : 7;
				for (int d = fits; d > 0; d--) {
					fmt_sig(b, lists[l][r], d);
					if ((int)strlen(b) <= fits)
						break;
				}
			}
			draw_text_align(x + W - 3, y, C_BLACK, DTEXT_RIGHT, b);
		}
	}
	int y = PLOT_H - LINE_H;
	drect(0, y - 1, SCREEN_W - 1, PLOT_H - 1, C_SELECT);
	if (notice)
		draw_text(8, y + 1, C_RED, notice);
	else if (row < list_len[col]) {
		fmt_sig(b, lists[col][row], 15);
		sprintf(c, "L%d(%d) = %s", col + 1, row + 1, isnan(lists[col][row]) ? "missing" : b);
		draw_text(8, y + 1, C_BLACK, c);
	}
	else
		draw_text(8, y + 1, C_GREYTXT, "Type a number, then EXE");
	sprintf(c, "%d values", list_len[col]);
	if (!notice)
		draw_text_align(SCREEN_W - 8, y + 1, C_GREYTXT, DTEXT_RIGHT, c);
	fkey_bar(keys);
	dupdate();
}

/* Asks for the value of the cell, and goes to the next one below */
static void enter(const char *first)
{
	double *l = lists[col], x;
	char name[16], old[32] = "", *e;
	if (row == ROWS)
		return;
	sprintf(name, "L%d(%d) =", col + 1, row + 1);
	if (!first && row < list_len[col] && !isnan(l[row])) {
		/* as the expression parser reads it */
		fmt_sig(old, l[row], 15);
		if ((e = strchr(old, 'e'))) {
			char power[8];
			strcpy(power, e + 1);
			sprintf(e, "*10^%s", power);
		}
		first = old;
	}
	if (!prompt(name, first, &x))
		return;
	l[row] = x;
	if (row == list_len[col])
		list_len[col]++;
	changed = true;
	if (row < ROWS - 1)
		row++;
}

static void clear_menu(void)
{
	char this[20];
	sprintf(this, "Clear L%d", col + 1);
	const menu_item_t items[] = {{this, NULL, -1, 0}, {"Clear all lists", NULL, -1, 0}};
	int k = popup(4, items, 2);
	for (int l = 0; l < LISTS; l++)
		if (k == 1 || (k == 0 && l == col)) {
			list_len[l] = 0;
			changed = true;
		}
	if (k >= 0)
		row = 0;
}

static void sort_menu(void)
{
	char up[30], down[30];
	sprintf(up, "Rows by L%d, up", col + 1);
	sprintf(down, "Rows by L%d, down", col + 1);
	const menu_item_t items[] = {{up, NULL, -1, 0}, {down, NULL, -1, 0}};
	int k = popup(3, items, 2);
	if (k < 0)
		return;
	stat_sort(col, k == 1);
	changed = true;
	row = 0;
}

/* The first way to draw what is in the lists: a histogram of a single list, or points */
static void first_plot(void)
{
	int x = 0;
	while (x < LISTS && !list_len[x])
		x++;
	int y = x + 1;
	while (y < LISTS && !list_len[y])
		y++;
	if (y < LISTS)
		show_plot(P_SCATTER, x, y, -1);
	else if (x < LISTS)
		show_plot(P_HISTOGRAM, x, 0, -1);
}

static screen_t table_key(key_event_t ev, screen_t back)
{
	double *l = lists[col];
	int *n = &list_len[col];
	const char *t = key_text(ev, NULL);
	notice = NULL;
	if (t) {
		if (ev.type != KEYEV_HOLD)
			enter(t);
		return S_DATA;
	}
	switch (ev.key) {
	case KEY_UP:
		row = ev.shift ? 0 : row - 1;
		break;
	case KEY_DOWN:
		row = ev.shift ? *n : row + 1;
		break;
	case KEY_LEFT:
		col = (col + LISTS - 1) % LISTS;
		break;
	case KEY_RIGHT:
		col = (col + 1) % LISTS;
		break;
	}
	/* the cursor can be on the first empty cell */
	int last = list_len[col] < ROWS ? list_len[col] : ROWS - 1;
	row = row < 0 ? 0 : row > last ? last : row;
	if (ev.type == KEYEV_HOLD)
		return S_DATA;
	screen_t next = S_DATA;
	switch (ev.key) {
	case KEY_EXE:
		enter(NULL);
		break;
	case KEY_DEL:
		/* SHIFT DEL: a new cell here */
		if (ev.shift && row < *n && *n < ROWS) {
			memmove(l + row + 1, l + row, (*n - row) * sizeof *l);
			l[row] = 0;
			++*n;
			changed = true;
		}
		else if (!ev.shift && row < *n) {
			memmove(l + row, l + row + 1, (*n - row - 1) * sizeof *l);
			--*n;
			changed = true;
		}
		break;
	case KEY_F1:
		next = plots_screen();
		break;
	case KEY_F2:
		next = regression_screen();
		break;
	case KEY_F3:
		next = onevar_screen(col);
		break;
	case KEY_F4:
		sort_menu();
		break;
	case KEY_F5:
		clear_menu();
		break;
	case KEY_F6:
		if (!splots_any())
			first_plot();
		if (splots_any())
			return S_GRAPH_FIT;
		notice = "No data to draw";
		break;
	case KEY_EXIT:
		return back;
	}
	return next;
}

screen_t data_screen(screen_t back)
{
	for (;;) {
		draw_table();
		screen_t next = table_key(data_key(GETKEY_DEFAULT | GETKEY_REP_ALL), back);
		if (next != S_DATA) {
			data_save();
			return next;
		}
	}
}
