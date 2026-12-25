// FastGraph: a function grapher for the fx-CG50 that shows how long each redraw takes.

#include "app.h"
#include "input.h"
#include "num.h"
#include "prof.h"
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <gint/drivers/keydev.h>
#include <stdio.h>
#include <string.h>

slider_t sliders[EXPR_PARAMS];

/* Colours that read well on white, in RGB565 (C_RGB takes 0..31 per channel) */
const uint16_t palette[NCOLORS] = {
	C_RGB(0, 8, 28),   /* blue */
	C_RGB(28, 2, 2),   /* red */
	C_RGB(0, 20, 4),   /* green */
	C_RGB(31, 14, 0),  /* orange */
	C_RGB(18, 4, 24),  /* purple */
	C_RGB(0, 18, 20),  /* teal */
	C_RGB(28, 4, 20),  /* magenta */
	C_RGB(0, 0, 0),    /* black */
};

static void set(int i, const char *text, int color, int width, bool on)
{
	strncpy(eqs[i].text, text, TEXT_MAX);
	eqs[i].color = color;
	eqs[i].width = width;
	eqs[i].on = on;
}

static void defaults(void)
{
	set(0, "3sin(x)", 0, 2, true);
	set(1, "x^2/4-3", 1, 2, true);
	set(2, "tan(x)", 2, 1, true);
	set(3, "4cos(2x)exp(-x^2/30)", 3, 3, true);
	set(4, "", 4, 2, false);
	set(5, "", 5, 2, false);
	for (int i = 0; i < EXPR_PARAMS; i++) {
		sliders[i] = (slider_t){-5, 5, 0.1};
		expr_set_param(i, 1);
	}
}

/* The equations are kept in a text file in the storage memory, one per line:
   "<on> <color> <width> <expression>", then the sliders: "<letter> <value> <min> <max> <step>".
   BFile calls need the OS, hence the world switch. */
#define CONFIG "/FastGraph.txt"

static int do_load(void)
{
	FILE *f = fopen(CONFIG, "r");
	if (!f)
		return -1;
	char line[TEXT_MAX + 16];
	for (int i = 0; i < NEQ && fgets(line, sizeof line, f); i++) {
		int on, color, width, n = 0;
		if (sscanf(line, "%d %d %d %n", &on, &color, &width, &n) < 3)
			break;
		char *text = line + n;
		text[strcspn(text, "\r\n")] = 0;
		if (color < 0 || color >= NCOLORS)
			color = i % NCOLORS;
		if (width < 1 || width > WIDTH_MAX)
			width = 2;
		set(i, text, color, width, on != 0);
	}
	while (fgets(line, sizeof line, f)) {
		char c, t[4][24];
		double x[4];
		if (sscanf(line, "%c %23s %23s %23s %23s", &c, t[0], t[1], t[2], t[3]) != 5 || !strchr(expr_param_names, c))
			continue;
		int i = strchr(expr_param_names, c) - expr_param_names, ok = i < EXPR_PARAMS;
		for (int k = 0; k < 4 && ok; k++)
			ok = !parse_number(t[k], &x[k]);
		if (ok && x[1] < x[2] && x[3] > 0) {
			expr_set_param(i, x[0]);
			sliders[i] = (slider_t){x[1], x[2], x[3]};
		}
	}
	fclose(f);
	return 0;
}

static int do_save(void)
{
	FILE *f = fopen(CONFIG, "w");
	if (!f)
		return -1;
	for (int i = 0; i < NEQ; i++)
		fprintf(f, "%d %d %d %s\n", eqs[i].on, eqs[i].color, eqs[i].width, eqs[i].text);
	for (int i = 0; i < EXPR_PARAMS; i++) {
		double x[4] = {expr_param[i], sliders[i].min, sliders[i].max, sliders[i].step};
		fprintf(f, "%c", expr_param_names[i]);
		for (int k = 0; k < 4; k++) {
			/* 1.5e-7 is written as the expression parser reads it */
			char t[32], *e;
			fmt_sig(t, x[k], 9);
			if ((e = strchr(t, 'e')))
				*e = 0;
			fprintf(f, e ? " %s*10^%s" : " %s", t, e ? e + 1 : "");
		}
		fprintf(f, "\n");
	}
	fclose(f);
	return 0;
}

void config_load(void)
{
	gint_world_switch(GINT_CALL(do_load));
}

void config_save(void)
{
	gint_world_switch(GINT_CALL(do_save));
}

int main(void)
{
	prof_init();
	dfont(&font_8x13b);
	keydev_set_standard_repeats(keydev_std(), 300 * 1000, 40 * 1000);
	defaults();
	config_load();
	eqs_compile();

	view_t view;
	view_standard(&view);
	for (;;) {
		list_screen();
		config_save();
		graph_screen(&view);
		config_save();
	}
	prof_quit();
	return 1;
}
