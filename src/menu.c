#include "menu.h"

#include "gfx.h"
#include "text.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PX 60
#define PY 34
#define PW (screen_w - 120)
#define PH 356
#define ROW_H 26
#define ROWS 10

void menu_reset(Menu *m, const char *title, void (*on_close)(void)) {
	memset(m, 0, sizeof(*m));
	snprintf(m->title, sizeof(m->title), "%s", title);
	m->on_close = on_close;
}

MenuItem *menu_add(Menu *m, const char *label, MiType type) {
	if (m->n >= MENU_MAX) return &m->items[MENU_MAX - 1];
	MenuItem *it = &m->items[m->n++];
	memset(it, 0, sizeof(*it));
	it->label = label;
	it->type = type;
	return it;
}

void menu_header(Menu *m, const char *label) { menu_add(m, label, MI_HEADER); }

void menu_toggle(Menu *m, const char *label, int *val, const char *hint) {
	MenuItem *it = menu_add(m, label, MI_TOGGLE);
	it->val = val;
	it->hint = hint;
}

void menu_enum(Menu *m, const char *label, int *val, const char **names, const char *hint) {
	MenuItem *it = menu_add(m, label, MI_ENUM);
	it->val = val;
	it->names = names;
	it->hint = hint;
	int n = 0;
	while (names[n]) n++;
	it->max = n - 1;
}

void menu_int(Menu *m, const char *label, int *val, int min, int max, int step, const char *hint) {
	MenuItem *it = menu_add(m, label, MI_INT);
	it->val = val;
	it->min = min;
	it->max = max;
	it->step = step ? step : 1;
	it->hint = hint;
}

void menu_action(Menu *m, const char *label, void (*act)(int), int arg, const char *hint) {
	MenuItem *it = menu_add(m, label, MI_ACTION);
	it->act = act;
	it->arg = arg;
	it->hint = hint;
}

static bool visible(const MenuItem *it) { return !it->show_if || *it->show_if; }
static bool selectable(const MenuItem *it) { return it->type != MI_HEADER && visible(it); }

/* index among visible rows */
static int vis_index(Menu *m, int item) {
	int v = 0;
	for (int i = 0; i < item; i++) if (visible(&m->items[i])) v++;
	return v;
}

static void fix_sel(Menu *m, int dir) {
	if (m->n == 0) return;
	for (int k = 0; k < m->n; k++) {
		if (m->sel < 0) m->sel = m->n - 1;
		if (m->sel >= m->n) m->sel = 0;
		if (selectable(&m->items[m->sel])) return;
		m->sel += dir ? dir : 1;
	}
}

static int hold_y = 0, hold_x = 0;
static bool rep(int *h, bool on) {
	if (!on) { *h = 0; return false; }
	(*h)++;
	return *h == 1 || (*h > 18 && (*h - 18) % 4 == 0);
}

bool menu_update(Menu *m, const PadInput *in) {
	fix_sel(m, 1);
	if (in->down & PAD_CIRCLE) {
		if (m->on_close) m->on_close();
		return false;
	}
	bool up = (in->held & PAD_UP) || in->ly < -60, down = (in->held & PAD_DOWN) || in->ly > 60;
	bool left = (in->held & PAD_LEFT) || in->lx < -60, right = (in->held & PAD_RIGHT) || in->lx > 60;
	if (rep(&hold_y, up || down)) {
		int d = up ? -1 : 1;
		m->sel += d;
		fix_sel(m, d);
	}
	MenuItem *it = &m->items[m->sel];
	int dx = 0;
	if (rep(&hold_x, left || right)) dx = left ? -1 : 1;
	if (in->down & PAD_CROSS) {
		if (it->type == MI_ACTION || it->type == MI_TEXT) { if (it->act) it->act(it->arg); return true; }
		if (it->type == MI_TOGGLE) *it->val = !*it->val;
		else if (it->type == MI_ENUM) dx = 1;
	}
	if (dx && it->val) {
		if (it->type == MI_TOGGLE) *it->val = !*it->val;
		else if (it->type == MI_ENUM) { *it->val += dx; if (*it->val < 0) *it->val = it->max; if (*it->val > it->max) *it->val = 0; }
		else if (it->type == MI_INT) {
			*it->val += dx * it->step;
			if (*it->val < it->min) *it->val = it->min;
			if (*it->val > it->max) *it->val = it->max;
		}
	}
	/* keep the selection in view */
	int v = vis_index(m, m->sel);
	float target = m->scroll;
	if (v < target + 1) target = v - 1;
	if (v > target + ROWS - 2) target = v - (ROWS - 2);
	int total = vis_index(m, m->n);
	if (target > total - ROWS) target = total - ROWS;
	if (target < 0) target = 0;
	m->scroll += (target - m->scroll) * 0.35f;
	return true;
}

void menu_draw(Menu *m) {
	gfx_rect(0, 0, screen_w, screen_h, 0x040713D8u);
	draw_panel(PX, PY, PW, PH);
	text_draw_fit(PX + 24, PY + 14, m->title, 20, C_TEXT, ALIGN_LEFT, PW - 48);
	float top = PY + 50, lx = PX + 20, rx = PX + PW - 24;
	gfx_scissor(PX, top - 2, PW, ROWS * ROW_H + 4);
	int v = 0;
	for (int i = 0; i < m->n; i++) {
		MenuItem *it = &m->items[i];
		if (!visible(it)) continue;
		float y = top + (v - m->scroll) * ROW_H;
		v++;
		if (y < top - ROW_H || y > top + ROWS * ROW_H) continue;
		if (it->type == MI_HEADER) {
			text_draw_fit(lx, y + 8, it->label, 14, C_ACCENT, ALIGN_LEFT, rx - lx);
			gfx_rect(lx + text_width(it->label, 14) + 10, y + 17, rx - lx - text_width(it->label, 14) - 10, 1, 0x4D86FF50u);
			continue;
		}
		bool s = i == m->sel;
		if (s) gfx_round_rect(lx - 8, y + 2, rx - lx + 16, ROW_H - 3, 8, 0x4D86FFC8u, 0x2C55C8C8u);
		char val[96] = "";
		if (it->type == MI_TOGGLE) snprintf(val, sizeof(val), "%s", *it->val ? "On" : "Off");
		else if (it->type == MI_ENUM) snprintf(val, sizeof(val), "%s", it->names[*it->val < 0 ? 0 : *it->val > it->max ? it->max : *it->val]);
		else if (it->type == MI_INT) snprintf(val, sizeof(val), "%d", *it->val);
		else if (it->type == MI_TEXT) snprintf(val, sizeof(val), "%s", it->text && *it->text ? it->text : "(none)");
		/* the label gets whatever room the value leaves */
		float label_w = rx - lx - 6 - 24;
		if (*val) {
			float vw = text_width(val, 15), vmax = (rx - lx) * 0.55f;
			label_w -= (vw < vmax ? vw : vmax) + (s && it->type != MI_TEXT ? 18 : 0);
		}
		text_draw_fit(lx + 6, y + 5, it->label, 15, s ? C_TEXT : C_TEXT_DIM, ALIGN_LEFT, label_w);
		if (*val) {
			float maxw = (rx - lx) * 0.55f;
			text_draw_fit(rx, y + 5, val, 15, s ? C_TEXT : C_TEXT_DIM, ALIGN_RIGHT, maxw);
			if (s && it->type != MI_TEXT) {
				float w = text_width(val, 15);
				if (w > maxw) w = maxw;
				text_draw(rx - w - 8, y + 5, "<", 15, C_TEXT, ALIGN_RIGHT);
			}
		} else if (it->type == MI_ACTION) {
			text_draw(rx, y + 5, ">", 15, s ? C_TEXT : C_TEXT_DIM, ALIGN_RIGHT);
		}
	}
	gfx_scissor_reset();
	/* hint for the selected row */
	MenuItem *it = &m->items[m->sel];
	if (it->hint && visible(it)) text_draw_wrapped(PX + 24, PY + PH - 46, it->hint, 13, C_TEXT_DIM, PW - 48, 2);
}

/* ---- keyboard ---------------------------------------------------------------- */
static const char *KEYS[] = {
	"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789-_.", "!&'(),:;+?/#*",
};
#define KROWS 6
#define KCOLS 13

static bool kb_on = false;
static char kb_title[64], kb_text[128];
static int kb_max = 0, kb_r = 0, kb_c = 0, kb_hx = 0, kb_hy = 0;
static void (*kb_done)(const char *) = NULL;

void keyboard_open(const char *title, const char *initial, int maxlen, void (*done)(const char *)) {
	kb_on = true;
	snprintf(kb_title, sizeof(kb_title), "%s", title);
	snprintf(kb_text, sizeof(kb_text), "%s", initial ? initial : "");
	kb_max = maxlen < (int)sizeof(kb_text) - 1 ? maxlen : (int)sizeof(kb_text) - 1;
	kb_done = done;
	kb_r = kb_c = 0;
}

bool keyboard_active(void) { return kb_on; }

static void kb_type(char ch) {
	int n = strlen(kb_text);
	if (n < kb_max) { kb_text[n] = ch; kb_text[n + 1] = 0; }
}

void keyboard_update(const PadInput *in) {
	bool up = (in->held & PAD_UP) || in->ly < -60, down = (in->held & PAD_DOWN) || in->ly > 60;
	bool left = (in->held & PAD_LEFT) || in->lx < -60, right = (in->held & PAD_RIGHT) || in->lx > 60;
	if (rep(&kb_hy, up || down)) kb_r = (kb_r + (up ? -1 : 1) + KROWS + 1) % (KROWS + 1);
	if (rep(&kb_hx, left || right)) {
		int cols = kb_r == KROWS ? 3 : KCOLS;
		kb_c = (kb_c + (left ? -1 : 1) + cols) % cols;
	}
	if (kb_r == KROWS && kb_c > 2) kb_c = 2;
	if (in->down & PAD_CIRCLE) { kb_on = false; return; }
	if (in->down & PAD_SQUARE) { int n = strlen(kb_text); if (n) kb_text[n - 1] = 0; }
	if (in->down & PAD_TRIANGLE) kb_type(' ');
	if (in->down & PAD_START) { kb_on = false; if (kb_done) kb_done(kb_text); return; }
	if (in->down & PAD_CROSS) {
		if (kb_r < KROWS) kb_type(KEYS[kb_r][kb_c]);
		else if (kb_c == 0) kb_type(' ');
		else if (kb_c == 1) { int n = strlen(kb_text); if (n) kb_text[n - 1] = 0; }
		else { kb_on = false; if (kb_done) kb_done(kb_text); }
	}
}

void keyboard_draw(void) {
	gfx_rect(0, 0, screen_w, screen_h, 0x040713E0u);
	draw_panel(PX, PY, PW, PH);
	text_draw_fit(PX + 24, PY + 14, kb_title, 18, C_TEXT, ALIGN_LEFT, PW - 48);
	/* text box */
	gfx_round_rect(PX + 20, PY + 46, PW - 40, 32, 10, 0x0A1030FFu, 0x0A1030FFu);
	char shown[140];
	static int blink = 0;
	blink++;
	snprintf(shown, sizeof(shown), "%s%s", kb_text, (blink / 20) % 2 ? "_" : "");
	text_draw_fit(PX + 32, PY + 53, shown, 17, C_TEXT, ALIGN_LEFT, PW - 64);
	float kw = 30, kh = 30, gap = 4;
	float total = KCOLS * kw + (KCOLS - 1) * gap, x0 = (screen_w - total) / 2, y0 = PY + 92;
	for (int r = 0; r < KROWS; r++)
		for (int c = 0; c < KCOLS; c++) {
			float x = x0 + c * (kw + gap), y = y0 + r * (kh + gap);
			bool s = r == kb_r && c == kb_c;
			gfx_round_rect(x, y, kw, kh, 7, s ? C_ACCENT : 0x2A3566FFu, s ? C_ACCENT_DK : 0x1A2248FFu);
			char k[2] = { KEYS[r][c], 0 };
			text_draw(x + kw / 2, y + 6, k, 16, C_TEXT, ALIGN_CENTER);
		}
	const char *wide[3] = { "Space", "Delete", "Done" };
	float ww = (total - 2 * gap) / 3, y = y0 + KROWS * (kh + gap);
	for (int c = 0; c < 3; c++) {
		float x = x0 + c * (ww + gap);
		bool s = kb_r == KROWS && kb_c == c;
		gfx_round_rect(x, y, ww, kh, 7, s ? C_ACCENT : 0x2A3566FFu, s ? C_ACCENT_DK : 0x1A2248FFu);
		text_draw(x + ww / 2, y + 6, wide[c], 15, C_TEXT, ALIGN_CENTER);
	}
}

/* ---- yes / no ------------------------------------------------------------------- */
static bool cf_on = false;
static char cf_q[200];
static void (*cf_yes)(void) = NULL;

void confirm_open(const char *question, void (*yes)(void)) {
	cf_on = true;
	snprintf(cf_q, sizeof(cf_q), "%s", question);
	cf_yes = yes;
}

bool confirm_active(void) { return cf_on; }

void confirm_update(const PadInput *in) {
	if (in->down & PAD_CIRCLE) cf_on = false;
	else if (in->down & PAD_CROSS) { cf_on = false; if (cf_yes) cf_yes(); }
}

void confirm_draw(void) {
	gfx_rect(0, 0, screen_w, screen_h, 0x040713C0u);
	float pw = 460, ph = 150, px = (screen_w - pw) / 2, py = 130;
	draw_panel(px, py, pw, ph);
	text_draw_wrapped(px + 26, py + 26, cf_q, 17, C_TEXT, pw - 52, 3);
	float x = px + 26;
	x = hint(x, py + ph - 26, B_CROSS, "Yes");
	hint(x, py + ph - 26, B_CIRCLE, "No");
}
