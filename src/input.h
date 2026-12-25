// Keyboard input shared by the screens: typing expressions, F-key labels, pop-up menus, prompts.
#pragma once
#include <stdbool.h>
#include <gint/keyboard.h>
#include "app.h"

/* The text a key types, or NULL. fkeys: what F1 to F5 type, or NULL. */
const char *key_text(key_event_t ev, const char *const *fkeys);

/* What the F-keys type in the editor, a page at a time; F6 goes to the next page */
#define EDIT_PAGES 5
extern const char *const edit_keys[EDIT_PAGES][6];

/* A line of text being edited, of which `shown` characters fit on the screen */
typedef struct {
	char buf[TEXT_MAX + 1];
	int cursor, scroll, shown;
} line_t;

void line_set(line_t *l, const char *text, int shown);
void line_type(line_t *l, const char *text);
void line_move(line_t *l, int cursor);
/* Typing, deleting and moving; false if the key means nothing to the line */
bool line_key(line_t *l, key_event_t ev, const char *const *fkeys);

/* The labels of F1 to F6 at the bottom of the screen; fkey_tab: one of them, or shown pressed */
void fkey_bar(const char *const labels[6]);
void fkey_tab(int i, const char *label, bool active);

typedef struct {
	const char *text;
	const char *hint;       /* its shortcut, or NULL */
	int check;              /* 1 or 0: an on/off setting; -1: a command */
	uint16_t color;
} menu_item_t;

/* A menu above F-key `tab` (0..5), over what is on the screen. Returns the item chosen with its
   digit (1 to 9, then 0) or with the arrows and EXE; -1 if left with EXIT or an F-key. */
int popup(int tab, const menu_item_t *items, int n);

/* Asks for a number ("2.5", "pi/3") on a line at the bottom of the plot; first: text already
   typed, or NULL. false: cancelled. */
bool prompt(const char *label, const char *first, double *value);

/* Compiles a constant expression; NULL, or what is wrong with it */
const char *parse_number(const char *text, double *value);
