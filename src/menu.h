#ifndef TSTATION_MENU_H
#define TSTATION_MENU_H

#include <stdbool.h>

#include "pad.h"

/* A list of settings in a panel: Left/Right change a value, Cross runs an
 * action, Circle closes. Also an on-screen keyboard and a yes/no question. */

typedef enum { MI_HEADER, MI_TOGGLE, MI_ENUM, MI_INT, MI_ACTION, MI_TEXT } MiType;

typedef struct {
	const char *label;
	MiType type;
	int *val;              /* TOGGLE / ENUM / INT */
	int min, max, step;    /* INT */
	const char **names;    /* ENUM: NULL-terminated */
	void (*act)(int arg);  /* ACTION (and TEXT: opens the keyboard) */
	int arg;
	const int *show_if;    /* hidden while *show_if == 0 */
	char *text;            /* TEXT: current value shown */
	const char *hint;      /* shown under the list for the selected row */
} MenuItem;

#define MENU_MAX 80

typedef struct {
	char title[96];
	MenuItem items[MENU_MAX];
	int n;
	int sel;
	float scroll;
	void (*on_close)(void);
} Menu;

void menu_reset(Menu *m, const char *title, void (*on_close)(void));
MenuItem *menu_add(Menu *m, const char *label, MiType type);
void menu_header(Menu *m, const char *label);
void menu_toggle(Menu *m, const char *label, int *val, const char *hint);
void menu_enum(Menu *m, const char *label, int *val, const char **names, const char *hint);
void menu_int(Menu *m, const char *label, int *val, int min, int max, int step, const char *hint);
void menu_action(Menu *m, const char *label, void (*act)(int), int arg, const char *hint);

/* returns false once closed */
bool menu_update(Menu *m, const PadInput *in);
void menu_draw(Menu *m);

/* on-screen keyboard: done(text) is called with the result, or not at all if cancelled */
void keyboard_open(const char *title, const char *initial, int maxlen, void (*done)(const char *));
bool keyboard_active(void);
void keyboard_update(const PadInput *in);
void keyboard_draw(void);

/* yes/no */
void confirm_open(const char *question, void (*yes)(void));
bool confirm_active(void);
void confirm_update(const PadInput *in);
void confirm_draw(void);

#endif
