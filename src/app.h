// FastGraph: shared state and screens.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <gint/display.h>
#include "eqn.h"
#include "view.h"

#define NCOLORS 8
#define WIDTH_MAX 6

/* A parameter's slider; its value is expr_param[] */
typedef struct {
	double min, max, step;
} slider_t;

extern slider_t sliders[EXPR_PARAMS];
extern const uint16_t palette[NCOLORS];
extern font_t font_8x13b;

/* Screen layout: 396x224; the graph (PLOT_W x PLOT_H, view.h) leaves the bottom rows to the
   F-key labels */
#define SCREEN_W 396
#define SCREEN_H 224
#define BAR_H (SCREEN_H - PLOT_H)
#define LINE_H 16

#define C_TITLE   C_RGB(3, 6, 14)
#define C_SELECT  C_RGB(26, 28, 31)
#define C_GREYTXT C_RGB(16, 16, 16)
#define C_FKEY    C_RGB(6, 8, 12)

void config_load(void);
void config_save(void);

/* Turns off the equations that FastGraph starts with, unless they were changed */
void examples_off(void);

/* The screens; each returns the one to go to. S_GRAPH_FIT: the graph, in a window that shows the
   data. */
typedef enum { S_LIST, S_GRAPH, S_GRAPH_FIT, S_DATA } screen_t;
screen_t list_screen(void);     /* the Y= list */
screen_t graph_screen(view_t *v, bool fit_data);
