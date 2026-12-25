// The Y= list: six equations with their colour, line width and on/off state, and the editor.

#include "app.h"
#include "input.h"
#include <gint/keyboard.h>
#include <string.h>

#define TITLE_H 20
#define ROW_Y0 24
#define ROW_H 27
#define MSG_Y (PLOT_H - LINE_H - 2)
#define TEXT_X 70
#define TEXT_CHARS 31           /* characters of the expression shown per row */
#define WIDTH_X 330             /* thickness preview */

static int sel = 0;

/* One row. When editing, buf/cursor/scroll describe the text being edited. */
static void draw_row(int i, bool selected, const char *buf, int cursor, int scroll)
{
	equation_t *e = &eqs[i];
	int y = ROW_Y0 + i * ROW_H;
	uint16_t color = palette[e->color];

	if (selected)
		drect(0, y, SCREEN_W - 1, y + ROW_H - 2, C_SELECT);

	/* colour swatch: filled when on, outlined when off */
	if (e->on)
		drect(6, y + 6, 20, y + 20, color);
	else
		drect_border(6, y + 6, 20, y + 20, C_NONE, 2, color);

	/* the other kinds have their own left side: r=, xy=, y'= */
	bool function = !e->text[0] || e->kind == K_FUNCTION;
	char name[5] = {'Y', '1' + i, function ? '=' : ':', 0};
	draw_text(28, y + 7, e->on ? C_BLACK : C_GREYTXT, name);

	const char *text = buf ? buf : e->text;
	int len = strlen(text);
	/* scroll is the edited row's; the others show their end */
	if (!buf)
		scroll = len > TEXT_CHARS ? len - TEXT_CHARS : 0;
	char shown[TEXT_CHARS + 1];
	int n = len - scroll < TEXT_CHARS ? len - scroll : TEXT_CHARS;
	memcpy(shown, text + scroll, n);
	shown[n] = 0;
	int tcolor = buf ? C_BLACK : !e->ok && e->text[0] ? C_RED : e->on ? C_BLACK : C_GREYTXT;
	draw_text(TEXT_X, y + 7, tcolor, shown);
	if (buf) {
		int cx = TEXT_X + (cursor - scroll) * 8;
		drect(cx - 1, y + 4, cx, y + 21, C_BLUE);
	}

	/* line thickness preview, in the curve's colour */
	int ty = y + 13 - (e->width - 1) / 2;
	drect(WIDTH_X, ty, WIDTH_X + 34, ty + e->width - 1, e->on ? color : C_GREYTXT);
	char w[3] = {'0' + e->width, 0};
	draw_text(WIDTH_X + 42, y + 7, C_GREYTXT, w);
}

static void draw(int editing, const char *buf, int cursor, int scroll, const char *msg, const char *hint)
{
	dclear(C_WHITE);
	drect(0, 0, SCREEN_W - 1, TITLE_H - 1, C_TITLE);
	draw_text(8, 4, C_WHITE, "FastGraph");
	draw_text_align(SCREEN_W - 8, 4, C_RGB(20, 22, 28), DTEXT_RIGHT,
		editing ? "EXE: ok  EXIT: cancel" : "EXE: edit  OPTN: statistics");

	for (int i = 0; i < NEQ; i++)
		draw_row(i, i == sel, editing && i == sel ? buf : NULL, cursor, scroll);

	if (msg)
		draw_text(8, MSG_Y, C_RED, msg);
	else if (hint)
		draw_text(8, MSG_Y, C_GREYTXT, hint);
	else if (!editing && eqs[sel].err)
		draw_textf(8, MSG_Y, C_RED, "Y%d: %s (at %d)", sel + 1, eqs[sel].err, eqs[sel].errpos + 1);

	static const char *const list_keys[6] = {"COLOR", "WIDTH", "ON/OFF", "CLEAR", "TYPE", "DRAW"};
	fkey_bar(editing ? edit_keys[editing - 1] : list_keys);
	dupdate();
}

/* Edits row sel, starting from text (and typing first if given). hint: how to write it, or NULL */
static void edit(const char *text, const char *first, const char *hint)
{
	line_t l;
	line_set(&l, text, TEXT_CHARS);
	if (first)
		line_type(&l, first);
	const char *msg = NULL;
	int page = 0;

	for (;;) {
		draw(1 + page, l.buf, l.cursor, l.scroll, msg, hint);
		msg = NULL;

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		if (line_key(&l, ev, edit_keys[page]))
			continue;
		if (ev.key == KEY_F6) {
			page = (page + 1) % EDIT_PAGES;
			continue;
		}
		if (ev.key == KEY_EXIT)
			return;
		if (ev.key == KEY_EXE) {
			equation_t *e = &eqs[sel];
			strcpy(e->text, l.buf);
			eqs_compile();
			if (e->text[0] && !e->ok) {
				line_move(&l, e->errpos);
				msg = e->err;
				continue;
			}
			e->on = e->text[0] != 0;
			return;
		}
	}
}

/* The kinds of curve: a choice starts a new equation with its left side, and an example. true: the
   data of the statistics were chosen instead */
static bool type_menu(void)
{
	static const menu_item_t items[] = {
		{"Function y=f(x)", NULL, -1, 0}, {"Polar r=f(t)", NULL, -1, 0}, {"Parametric x(t),y(t)", NULL, -1, 0},
		{"Relation = < >", NULL, -1, 0}, {"Slope field y'=f(x,y)", NULL, -1, 0},
		{"Statistics", "OPTN", -1, 0},
	};
	static const char *const start[][2] = {
		{"", "a*sin(x)   x^2|0<x<3   {1,2,3}x   Y1'"},
		{"r=", "r=2cos(3t)     r=t|0<t<6pi"},
		{"xy=", "xy=3cos(t),2sin(t)     ...|0<t<pi"},
		{"", "x^2+y^2=9     y<sin(x)"},
		{"y'=", "y'=x-y     y'=x-y|0,1 through (0,1)"},
	};
	fkey_tab(4, "TYPE", true);
	int k = popup(4, items, 6);
	if (k >= 0 && k < 5)
		edit(start[k][0], NULL, start[k][1]);
	return k == 5;
}

screen_t list_screen(void)
{
	for (;;) {
		draw(0, NULL, 0, 0, NULL, NULL);
		key_event_t ev = getkey_opt(GETKEY_DEFAULT, NULL);
		equation_t *e = &eqs[sel];
		const char *t = key_text(ev, NULL);
		/* typing on a row starts a new expression; F-keys are the list's own here */
		if (t) {
			edit("", t, NULL);
			continue;
		}
		switch (ev.key) {
		case KEY_UP:
			sel = (sel + NEQ - 1) % NEQ;
			break;
		case KEY_DOWN:
			sel = (sel + 1) % NEQ;
			break;
		case KEY_EXE:
			edit(e->text, NULL, NULL);
			break;
		case KEY_F1:
			e->color = (e->color + (ev.shift ? NCOLORS - 1 : 1)) % NCOLORS;
			break;
		case KEY_F2:
		case KEY_RIGHT:
			e->width = e->width % WIDTH_MAX + 1;
			break;
		case KEY_LEFT:
			e->width = e->width == 1 ? WIDTH_MAX : e->width - 1;
			break;
		case KEY_F3:
			e->on = !e->on && e->ok;
			break;
		case KEY_F4:
		case KEY_DEL:
			e->text[0] = 0;
			e->on = false;
			eqs_compile();
			break;
		case KEY_F5:
			if (type_menu())
				return S_DATA;
			break;
		case KEY_OPTN:
			return S_DATA;
		case KEY_F6:
			return S_GRAPH;
		}
	}
}
