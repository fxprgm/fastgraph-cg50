#include "input.h"
#include <math.h>
#include <string.h>

const char *const edit_keys[EDIT_PAGES][6] = {
	{"abs(", "sqrt(", "pi", "e", "exp(", ">"},
	{"a", "b", "c", "d", "k", ">"},
	{"x", "y", "t", "=", ",", ">"},
	{"|", "<", ">", "{", "}", ">"},
	{"Y", "'", "floor(", "sinh(", "cosh(", ">"},
};

const char *key_text(key_event_t ev, const char *const *fkeys)
{
	if (ev.alpha) {
		switch (ev.key) {
		case KEY_XOT:   return "a";
		case KEY_LOG:   return "b";
		case KEY_LN:    return "c";
		case KEY_SIN:   return "d";
		case KEY_COS:   return "e";
		case KEY_COMMA: return "k";
		case KEY_8:     return "n";
		case KEY_6:     return "r";
		case KEY_DIV:   return "t";
		case KEY_ADD:   return "x";
		case KEY_SUB:   return "y";
		}
		return NULL;
	}
	if (ev.shift) {
		switch (ev.key) {
		case KEY_SQUARE: return "sqrt(";
		case KEY_EXP:    return "pi";
		case KEY_LN:     return "e^(";
		case KEY_LOG:    return "10^(";
		case KEY_SIN:    return "asin(";
		case KEY_COS:    return "acos(";
		case KEY_TAN:    return "atan(";
		case KEY_MUL:    return "{";
		case KEY_DIV:    return "}";
		case KEY_DOT:    return "=";
		}
		return NULL;
	}
	switch (ev.key) {
	case KEY_0: return "0";
	case KEY_1: return "1";
	case KEY_2: return "2";
	case KEY_3: return "3";
	case KEY_4: return "4";
	case KEY_5: return "5";
	case KEY_6: return "6";
	case KEY_7: return "7";
	case KEY_8: return "8";
	case KEY_9: return "9";
	case KEY_DOT: return ".";
	case KEY_EXP: return "*10^";
	case KEY_NEG: return "-";
	case KEY_ADD: return "+";
	case KEY_SUB: return "-";
	case KEY_MUL: return "*";
	case KEY_DIV: return "/";
	case KEY_LEFTP: return "(";
	case KEY_RIGHTP: return ")";
	case KEY_COMMA: return ",";
	case KEY_XOT: return "x";
	case KEY_SQUARE: return "^2";
	case KEY_POWER: return "^";
	case KEY_SIN: return "sin(";
	case KEY_COS: return "cos(";
	case KEY_TAN: return "tan(";
	case KEY_LN: return "ln(";
	case KEY_LOG: return "log(";
	}
	if (fkeys && ev.key >= KEY_F1 && ev.key <= KEY_F5)
		return fkeys[ev.key - KEY_F1];
	return NULL;
}

void line_move(line_t *l, int cursor)
{
	l->cursor = cursor;
	if (l->cursor < l->scroll)
		l->scroll = l->cursor;
	if (l->cursor > l->scroll + l->shown - 1)
		l->scroll = l->cursor - l->shown + 1;
}

void line_set(line_t *l, const char *text, int shown)
{
	strcpy(l->buf, text);
	l->shown = shown;
	l->scroll = 0;
	line_move(l, strlen(text));
}

void line_type(line_t *l, const char *text)
{
	int n = strlen(text);
	char *at = l->buf + l->cursor;
	if (strlen(l->buf) + n > TEXT_MAX)
		return;
	memmove(at + n, at, strlen(at) + 1);
	memcpy(at, text, n);
	line_move(l, l->cursor + n);
}

bool line_key(line_t *l, key_event_t ev, const char *const *fkeys)
{
	const char *t = key_text(ev, fkeys);
	/* the variable of polar and parametric curves is t */
	if (ev.key == KEY_XOT && !ev.alpha && !ev.shift && (!strncmp(l->buf, "r=", 2) || !strncmp(l->buf, "xy=", 3)))
		t = "t";
	if (t) {
		line_type(l, t);
		return true;
	}
	int len = strlen(l->buf);
	switch (ev.key) {
	case KEY_LEFT:
		if (l->cursor > 0)
			line_move(l, l->cursor - 1);
		return true;
	case KEY_RIGHT:
		if (l->cursor < len)
			line_move(l, l->cursor + 1);
		return true;
	case KEY_UP:
		line_move(l, 0);
		return true;
	case KEY_DOWN:
		line_move(l, len);
		return true;
	case KEY_DEL:
		if (l->cursor > 0) {
			char *at = l->buf + l->cursor;
			memmove(at - 1, at, strlen(at) + 1);
			line_move(l, l->cursor - 1);
		}
		return true;
	case KEY_ACON:
		line_set(l, "", l->shown);
		return true;
	}
	return false;
}

void fkey_tab(int i, const char *label, bool active)
{
	int x = i * 66;
	drect(x, PLOT_H, x + 65, SCREEN_H - 1, C_WHITE);
	drect(x + 1, PLOT_H + 1, x + 64, SCREEN_H - 1, active ? C_SELECT : C_FKEY);
	if (label && label[0])
		draw_text_align(x + 33, PLOT_H + 3, active ? C_BLACK : C_WHITE, DTEXT_CENTER, label);
}

void fkey_bar(const char *const labels[6])
{
	for (int i = 0; i < 6; i++)
		fkey_tab(i, labels[i], false);
}

int popup(int tab, const menu_item_t *items, int n)
{
	enum { ROW = 15 };
	int w = 0, hints = 0;
	for (int i = 0; i < n; i++) {
		int t = strlen(items[i].text) * CHAR_W, h = items[i].hint ? strlen(items[i].hint) * CHAR_W + 12 : 0;
		if (items[i].check >= 0)
			h = 36;
		w = t > w ? t : w;
		hints = h > hints ? h : hints;
	}
	w += hints + 36;
	int x = tab * 66 + 1, y = PLOT_H - n * ROW - 5;
	if (x + w > SCREEN_W - 2)
		x = SCREEN_W - 2 - w;

	int sel = 0;
	for (;;) {
		drect_border(x, y, x + w, PLOT_H - 1, C_WHITE, 1, C_FKEY);
		for (int i = 0; i < n; i++) {
			const menu_item_t *m = &items[i];
			int ty = y + 3 + i * ROW;
			if (i == sel)
				drect(x + 2, ty, x + w - 2, ty + ROW - 1, C_SELECT);
			if (i < 10) {
				char d[2] = {'0' + (i + 1) % 10, 0};
				draw_text(x + 7, ty + 1, C_GREYTXT, d);
			}
			draw_text(x + 23, ty + 1, m->color, m->text);
			const char *h = m->check >= 0 ? (m->check ? "on" : "off") : m->hint;
			if (h)
				draw_text_align(x + w - 6, ty + 1, m->check == 1 ? C_BLACK : C_GREYTXT, DTEXT_RIGHT, h);
		}
		dupdate();
		key_event_t ev = getkey_opt(GETKEY_DEFAULT, NULL);
		int digit = ev.shift || ev.alpha ? -1 : keycode_digit(ev.key);
		if (digit >= 0) {
			int i = (digit + 9) % 10;
			if (i < n)
				return i;
			continue;
		}
		switch (ev.key) {
		case KEY_UP:
			sel = (sel + n - 1) % n;
			break;
		case KEY_DOWN:
			sel = (sel + 1) % n;
			break;
		case KEY_EXE:
			return sel;
		case KEY_EXIT:
		case KEY_F1: case KEY_F2: case KEY_F3: case KEY_F4: case KEY_F5: case KEY_F6:
			return -1;
		}
	}
}

const char *parse_number(const char *text, double *value)
{
	expr_t e;
	const char *err;
	int pos;
	if (expr_compile(&e, text, &err, &pos))
		return err;
	if (!expr_const(&e, value))
		return "a number expected";
	if (!isfinite(*value))
		return "undefined";
	return NULL;
}

bool prompt(const char *label, const char *first, double *value)
{
	int lw = strlen(label) * CHAR_W + 14;
	line_t l;
	line_set(&l, first ? first : "", (SCREEN_W - 8 - lw) / 8);
	const char *msg = NULL;
	for (;;) {
		int y = PLOT_H - 21;
		drect_border(0, y - (msg ? LINE_H : 0), SCREEN_W - 1, PLOT_H - 1, C_WHITE, 1, C_FKEY);
		if (msg)
			draw_text(8, y - LINE_H + 3, C_RED, msg);
		draw_text(8, y + 4, C_TITLE, label);
		char shown[TEXT_MAX + 1];
		strcpy(shown, l.buf + l.scroll);
		if ((int)strlen(shown) > l.shown)
			shown[l.shown] = 0;
		draw_text(lw, y + 4, C_BLACK, shown);
		int cx = lw + (l.cursor - l.scroll) * 8;
		drect(cx - 1, y + 2, cx, y + 18, C_BLUE);
		dupdate();

		key_event_t ev = getkey_opt(GETKEY_DEFAULT | GETKEY_REP_ALL, NULL);
		if (line_key(&l, ev, NULL))
			continue;
		if (ev.key == KEY_EXIT)
			return false;
		if (ev.key == KEY_EXE && l.buf[0]) {
			msg = parse_number(l.buf, value);
			if (!msg)
				return true;
		}
	}
}
