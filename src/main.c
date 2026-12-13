/* TStation: a cover-art launcher for PS2 games on the internal hard drive.
 * Picks a game and starts it with Open PS2 Loader. */
#include <kernel.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

#include "covers.h"
#include "games.h"
#include "gfx.h"
#include "image.h"
#include "launch.h"
#include "menu.h"
#include "oplcfg.h"
#include "settings.h"
#include "pad.h"
#include "system.h"
#include "text.h"
#include "ui.h"

#define VERSION "0.9"

extern unsigned char font_ttf[];
extern unsigned int size_font_ttf;

typedef enum { VIEW_CAROUSEL = 0, VIEW_GRID, VIEW_LIST, VIEW_COUNT } View;
typedef enum { MODE_BROWSE = 0, MODE_PROMPT, MODE_MESSAGE, MODE_CREDITS } Mode;

static View view = VIEW_CAROUSEL;
static Mode mode = MODE_BROWSE;
static int sel = 0;
static unsigned anim = 0;
static unsigned sel_frames = 0;      /* frames since the selection changed (marquee) */
static char message[256] = "";
static float prompt_t = 0;
static float disc_angle = 0;
static GSTEXTURE *tex_icon = NULL;   /* OPL ART <ID>_ICO: the disc art (OPL Manager's "Disc") */
static GSTEXTURE *tex_back = NULL;   /* <ID>_COV2: back cover */
static bool icon_is_disc = false;
static float flip_t = 0, flip_target = 0;
static int icon_for = -1;
static char cfg_opl[200] = "", cfg_neutrino[200] = "", cfg_exit[200] = "";
static bool cfg_480p = false;
static char last_id[16] = "";
static bool wants_neutrino(const Game *g);
static int where_for = -1;   /* start screen: which game the loader line is for */
static char state_path[200] = "";

/* ---- small helpers -------------------------------------------------------- */
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static rgba bg_at(float y) {
	return lerp_color(C_BG_TOP, C_BG_BOT, clampf(y / screen_h, 0, 1));
}

static void draw_background(void) {
	gfx_grad_v(0, 0, screen_w, screen_h, C_BG_TOP, C_BG_BOT);
	/* soft light from the top */
	gfx_ellipse(screen_w / 2, -60, 420, 170, 0x4D86FF14u);
	gfx_ellipse(screen_w / 2, -40, 260, 110, 0x4D86FF10u);
}

/* A DVD keep case: dark plastic with the cover set into it. */
static void draw_case(GSTEXTURE *cover, float x, float y, float w, float h, rgba tint) {
	u8 a = tint & 0xFF;
	gfx_round_rect(x + 3, y + 4, w, h, 5, WITH_ALPHA(0x000000FF, a / 3), WITH_ALPHA(0x000000FF, a / 3));
	gfx_round_rect(x, y, w, h, 5, WITH_ALPHA(C_CASE_EDGE, a), WITH_ALPHA(C_CASE, a));
	float in = w * 0.045f;
	if (cover) {
		gfx_tex(cover, x + in, y + in, w - in * 2, h - in * 2, tint);
	} else {
		gfx_grad_v(x + in, y + in, w - in * 2, h - in * 2, WITH_ALPHA(0x2B3A70FF, a), WITH_ALPHA(0x141C3CFF, a));
		gfx_rect(x + in, y + in, w - in * 2, h * 0.11f, WITH_ALPHA(0x0B0D14FF, a));
	}
	/* shine along the left edge of the sleeve */
	gfx_grad_v(x + in, y + in, w * 0.06f, h - in * 2, WITH_ALPHA(0xFFFFFF30, a / 6), WITH_ALPHA(0xFFFFFF00, 0));
}

static void draw_game_case(int i, float x, float y, float w, float h, u8 a) {
	float fade;
	GSTEXTURE *t = covers_get(i, &fade);
	if (t && fade < 1) {
		draw_case(NULL, x, y, w, h, WITH_ALPHA(0xFFFFFFFF, a));
		gfx_tex(t, x + w * 0.045f, y + w * 0.045f, w - w * 0.09f, h - w * 0.09f, WITH_ALPHA(0xFFFFFFFF, (u8)(a * fade)));
		return;
	}
	draw_case(t, x, y, w, h, WITH_ALPHA(0xFFFFFFFF, a));
}

/* ---- carousel (3D, projected on the CPU and drawn as flat quads) ---------- */
typedef struct { float x, y, z; } V3;
typedef struct { float x, y, d; } P2;

#define CAM_Y   0.52f
#define CAM_Z   2.70f
#define PITCH   0.06f
#define FOCAL   470.0f
#define CAR_CY  178.0f

static P2 project(V3 p) {
	float dx = p.x, dy = p.y - CAM_Y, dz = p.z - CAM_Z;
	float cp = cosf(PITCH), sp = sinf(PITCH);
	float vy = dy * cp - dz * sp;      /* up axis (0, cos, -sin) */
	float vz = -dy * sp - dz * cp;     /* forward (0, -sin, -cos) */
	if (vz < 0.1f) vz = 0.1f;
	P2 r = { screen_w / 2 + dx * FOCAL / vz, CAR_CY - vy * FOCAL / vz, vz };
	return r;
}

/* a textured (or plain) quad split into n x n pieces so the cover doesn't bend */
static void quad3d(GSTEXTURE *t, V3 tl, V3 tr, V3 bl, V3 br, rgba c, rgba plain_top, rgba plain_bot, bool flip_v) {
	const int n = 4;
	P2 grid[n + 1][n + 1];
	for (int j = 0; j <= n; j++)
		for (int i = 0; i <= n; i++) {
			float u = (float)i / n, v = (float)j / n;
			V3 top = { tl.x + (tr.x - tl.x) * u, tl.y + (tr.y - tl.y) * u, tl.z + (tr.z - tl.z) * u };
			V3 bot = { bl.x + (br.x - bl.x) * u, bl.y + (br.y - bl.y) * u, bl.z + (br.z - bl.z) * u };
			V3 q = { top.x + (bot.x - top.x) * v, top.y + (bot.y - top.y) * v, top.z + (bot.z - top.z) * v };
			grid[j][i] = project(q);
		}
	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++) {
			float xy[8] = { grid[j][i].x, grid[j][i].y, grid[j][i + 1].x, grid[j][i + 1].y,
			                grid[j + 1][i].x, grid[j + 1][i].y, grid[j + 1][i + 1].x, grid[j + 1][i + 1].y };
			if (t) {
				float W = t->Width, H = t->Height;
				float v0 = (float)j / n, v1 = (float)(j + 1) / n;
				if (flip_v) { v0 = 1 - v0; v1 = 1 - v1; }
				float u0 = (float)i / n * W, u1 = (float)(i + 1) / n * W;
				float uv[8] = { u0, v0 * H, u1, v0 * H, u0, v1 * H, u1, v1 * H };
				gfx_tex_quad(t, xy, uv, c);
			} else {
				rgba a = lerp_color(plain_top, plain_bot, (float)j / n), b = lerp_color(plain_top, plain_bot, (float)(j + 1) / n);
				gfx_quad(xy[0], xy[1], xy[2], xy[3], xy[4], xy[5], xy[6], xy[7], a, a, b, b);
			}
		}
}

static float car_pos = 0;

static void fan_place(float k, float *x, float *z, float *ang) {
	/* side cases turn to face the middle, their outer edges going back */
	const float A = 0.85f, X1 = 0.68f, X2 = 0.32f, Z1 = 0.45f;
	float ak = fabsf(k), s = k < 0 ? -1 : 1;
	if (ak < 1) { *x = k * X1; *z = -ak * Z1; *ang = k * A; }
	else { *x = s * (X1 + (ak - 1) * X2); *z = -Z1 - (ak - 1) * 0.05f; *ang = s * A; }
}

static void draw_case3d(int idx, float k, bool reflection) {
	const float W = 0.70f, H = 0.98f, D = 0.12f, Y0 = 0.49f;
	float x, z, ang;
	fan_place(k, &x, &z, &ang);
	float ca = cosf(ang), sa = sinf(ang);
	float fadek = clampf(1 - (fabsf(k) - 3.2f) / 1.5f, 0, 1);
	if (fadek <= 0) return;
	float fade;
	GSTEXTURE *t = covers_get(idx, &fade);
	u8 a = (u8)(255 * fadek * (t ? fade : 1));
	/* local box corners: front face at z=+D/2 */
#define RX(lx, lz) (x + (lx) * ca + (lz) * sa)
#define RZ(lx, lz) (z - (lx) * sa + (lz) * ca)
	float hw = W / 2, fz = D / 2;
	float ytop = Y0 + H / 2, ybot = Y0 - H / 2;
	if (reflection) { float t2 = ytop; ytop = -ybot; ybot = -t2; }
	V3 ftl = { RX(-hw, fz), ytop, RZ(-hw, fz) }, ftr = { RX(hw, fz), ytop, RZ(hw, fz) };
	V3 fbl = { RX(-hw, fz), ybot, RZ(-hw, fz) }, fbr = { RX(hw, fz), ybot, RZ(hw, fz) };
	/* side (spine) toward the centre: the left edge for cases on the right */
	float sx = k > 0 ? -hw : hw;
	V3 stl = { RX(sx, -fz), ytop, RZ(sx, -fz) }, sbl = { RX(sx, -fz), ybot, RZ(sx, -fz) };
	V3 etl = { RX(sx, fz), ytop, RZ(sx, fz) }, ebl = { RX(sx, fz), ybot, RZ(sx, fz) };
	u8 ra = reflection ? a / 5 : a;
	if (fabsf(k) > 0.02f) {
		/* the spine label when there is one (ART/<ID>_LAB), plain plastic otherwise */
		GSTEXTURE *sp = covers_get_spine(idx);
		rgba st = WITH_ALPHA(0xD8D8D8FF, ra);
		if (k > 0) quad3d(sp, stl, etl, sbl, ebl, st, WITH_ALPHA(0x2A2D38FF, ra), WITH_ALPHA(0x101117FF, ra), reflection);
		else quad3d(sp, etl, stl, ebl, sbl, st, WITH_ALPHA(0x2A2D38FF, ra), WITH_ALPHA(0x101117FF, ra), reflection);
	}
	quad3d(NULL, ftl, ftr, fbl, fbr, 0, WITH_ALPHA(C_CASE_EDGE, ra), WITH_ALPHA(C_CASE, ra), false);
	/* the cover, set slightly into the case */
	float in = 0.035f;
	V3 ctl = { RX(-hw + in, fz + 0.002f), ytop - in, RZ(-hw + in, fz + 0.002f) };
	V3 ctr = { RX(hw - in, fz + 0.002f), ytop - in, RZ(hw - in, fz + 0.002f) };
	V3 cbl = { RX(-hw + in, fz + 0.002f), ybot + in, RZ(-hw + in, fz + 0.002f) };
	V3 cbr = { RX(hw - in, fz + 0.002f), ybot + in, RZ(hw - in, fz + 0.002f) };
	/* the reflection is upside down: its texture is flipped (flip_v) */
	if (t) quad3d(t, ctl, ctr, cbl, cbr, WITH_ALPHA(0xFFFFFFFF, ra), 0, 0, reflection);
	else quad3d(NULL, ctl, ctr, cbl, cbr, 0, WITH_ALPHA(0x2B3A70FF, ra), WITH_ALPHA(0x141C3CFF, ra), false);
#undef RX
#undef RZ
}

static void draw_carousel(void) {
	int n = games_count();
	/* floor */
	P2 h = project((V3){ 0, 0, -1.5f });
	gfx_grad_v(0, h.y, screen_w, screen_h - h.y, WITH_ALPHA(C_BG_BOT, 0x00), WITH_ALPHA(0x03050EFF, 0xB0));
	int lo = (int)floorf(car_pos) - 5, hi = (int)ceilf(car_pos) + 5;
	/* far to near so nearer cases cover farther ones; reflections first */
	for (int pass = 0; pass < 2; pass++)
		for (int d = 6; d >= 0; d--)
			for (int sgn = -1; sgn <= 1; sgn += 2) {
				if (d == 0 && sgn > 0) continue;
				int i = (int)roundf(car_pos) + sgn * d;
				if (i < lo || i > hi || i < 0 || i >= n) continue;
				draw_case3d(i, i - car_pos, pass == 0);
			}
	/* title under the cases */
	Game *g = games_get(sel);
	if (g) {
		text_draw_marquee(screen_w / 2 + 1, 352, g->title, 20, 0x000000C0u, ALIGN_CENTER, 520, sel_frames);
		text_draw_marquee(screen_w / 2, 350, g->title, 20, C_TEXT, ALIGN_CENTER, 520, sel_frames);
		text_draw(screen_w / 2, 377, g->id, 13, C_TEXT_DIM, ALIGN_CENTER);
	}
}

/* ---- grid ----------------------------------------------------------------- */
#define GRID_COLS 6
#define GRID_ROWS 3
#define GRID_W    74
#define GRID_H    104
#define GRID_GX   18
#define GRID_GY   14
#define GRID_TOP  44

static float grid_scroll = 0, grid_target = 0, hl_col = 0, hl_row = 0;
static bool hl_ready = false;
static unsigned grid_step_tick = 0;

static void draw_grid(void) {
	int n = games_count();
	float total_w = GRID_COLS * GRID_W + (GRID_COLS - 1) * GRID_GX;
	float left = (screen_w - total_w) / 2;
	float pitch = GRID_H + GRID_GY;
	float view_h = GRID_ROWS * GRID_H + (GRID_ROWS - 1) * GRID_GY;
	int first = (int)floorf(grid_scroll) - 1;
	gfx_scissor(0, GRID_TOP - 10, screen_w, view_h + 20);
	for (int r = first; r <= first + GRID_ROWS + 2; r++) {
		float y = floorf(GRID_TOP + (r - grid_scroll) * pitch + 0.5f);
		for (int c = 0; c < GRID_COLS; c++) {
			int i = r * GRID_COLS + c;
			if (i < 0 || i >= n || i == sel) continue;
			draw_game_case(i, left + c * (GRID_W + GRID_GX), y, GRID_W, GRID_H, 0xFF);
		}
	}
	gfx_scissor_reset();
	/* soft fades at the top and bottom edges */
	gfx_grad_v(0, GRID_TOP - 12, screen_w, 18, bg_at(GRID_TOP - 12), WITH_ALPHA(bg_at(GRID_TOP), 0));
	gfx_grad_v(0, GRID_TOP + view_h - 6, screen_w, 18, WITH_ALPHA(bg_at(GRID_TOP + view_h), 0), bg_at(GRID_TOP + view_h + 12));

	/* highlight, gliding to where the selection will rest */
	if (sel >= 0 && sel < n) {
		float x = left + hl_col * (GRID_W + GRID_GX), y = floorf(GRID_TOP + hl_row * pitch + 0.5f);
		float grow = 1.16f, w = GRID_W * grow, hh = GRID_H * grow;
		float cx = x + GRID_W / 2, cy = y + GRID_H / 2;
		gfx_round_rect(cx - w / 2 - 5, cy - hh / 2 - 5, w + 10, hh + 10, 8, 0x4D86FFC0u, 0x1E3A8CC0u);
		draw_game_case(sel, cx - w / 2, cy - hh / 2, w, hh, 0xFF);
		/* name tag */
		Game *g = games_get(sel);
		if (g) {
			float tw = text_width(g->title, 14);
			if (tw > 260) tw = 260;
			float ty = cy + hh / 2 + 6;
			if (ty > GRID_TOP + view_h - 10) ty = cy - hh / 2 - 28;
			float tx = clampf(cx - tw / 2 - 8, 6, screen_w - tw - 22);
			gfx_round_rect(tx, ty, tw + 16, 22, 11, 0x0B1230E8u, 0x0B1230E8u);
			text_draw_marquee(tx + 8, ty + 3, g->title, 14, C_TEXT, ALIGN_LEFT, tw, sel_frames);
		}
	}
}

static void update_grid_scroll(void) {
	int row = sel / GRID_COLS;
	float target = grid_target;
	if (row < target) target = row;
	if (row > target + GRID_ROWS - 1) target = row - (GRID_ROWS - 1);
	int rows = (games_count() + GRID_COLS - 1) / GRID_COLS;
	float maxs = rows > GRID_ROWS ? rows - GRID_ROWS : 0;
	target = clampf(target, 0, maxs);
	grid_target = target;
	float d = target - grid_scroll;
	float v = d * 0.4f, vmax = 0.2f + 0.15f * (fabsf(d) > 1 ? fabsf(d) - 1 : 0);
	v = clampf(v, -vmax, vmax);
	grid_scroll += v;
	if (fabsf(target - grid_scroll) * (GRID_H + GRID_GY) < 0.5f) grid_scroll = target;

	float tc = sel % GRID_COLS, tr = row - grid_target;
	if (view != VIEW_GRID || !hl_ready) { hl_col = tc; hl_row = tr; hl_ready = view == VIEW_GRID; }
	hl_col += (tc - hl_col) * 0.45f;
	hl_row += (tr - hl_row) * 0.45f;
	if (fabsf(tc - hl_col) * GRID_W < 0.5f) hl_col = tc;
	if (fabsf(tr - hl_row) * GRID_H < 0.5f) hl_row = tr;
}

/* ---- list ----------------------------------------------------------------- */
#define LIST_ROWS 11
#define LIST_ROW_H 30
static float list_top = 0;

static void draw_list(void) {
	int n = games_count();
	/* big case on the left */
	draw_game_case(sel, 36, 58, 196, 274, 0xFF);
	Game *g = games_get(sel);
	if (g) text_draw(36 + 98, 342, g->id, 13, C_TEXT_DIM, ALIGN_CENTER);

	float x = 262, w = screen_w - x - 28, y0 = 44;
	gfx_scissor(x - 4, y0 - 2, w + 8, LIST_ROWS * LIST_ROW_H + 4);
	int first = (int)floorf(list_top);
	for (int r = first; r <= first + LIST_ROWS + 1; r++) {
		if (r < 0 || r >= n) continue;
		float y = floorf(y0 + (r - list_top) * LIST_ROW_H + 0.5f);
		Game *gg = games_get(r);
		if (r == sel) {
			gfx_round_rect(x, y, w, LIST_ROW_H - 3, 8, 0x4D86FFE0u, 0x2C55C8E0u);
			text_draw_marquee(x + 12, y + 5, gg->title, 16, C_TEXT, ALIGN_LEFT, w - 24, sel_frames);
		} else {
			text_draw_fit(x + 12, y + 5, gg->title, 16, C_TEXT_DIM, ALIGN_LEFT, w - 24);
		}
	}
	gfx_scissor_reset();
	/* scroll bar */
	if (n > LIST_ROWS) {
		float bh = LIST_ROWS * LIST_ROW_H, th = clampf(bh * LIST_ROWS / n, 18, bh);
		float ty = y0 + (bh - th) * (list_top / (n - LIST_ROWS));
		gfx_round_rect(screen_w - 16, y0, 4, bh, 2, 0xFFFFFF20u, 0xFFFFFF20u);
		gfx_round_rect(screen_w - 16, ty, 4, th, 2, C_ACCENT, C_ACCENT);
	}
}

static void update_list_scroll(void) {
	int n = games_count();
	float target = list_top;
	if (sel < target + 2) target = sel - 2;
	if (sel > target + LIST_ROWS - 3) target = sel - (LIST_ROWS - 3);
	target = clampf(target, 0, n > LIST_ROWS ? n - LIST_ROWS : 0);
	float d = target - list_top;
	list_top += clampf(d * 0.35f, -0.6f, 0.6f);
	if (fabsf(target - list_top) * LIST_ROW_H < 0.5f) list_top = target;
}

/* ---- start screen --------------------------------------------------------- */
static void load_icon(int idx) {
	if (icon_for == idx) return;
	gfx_tex_free(tex_icon);
	gfx_tex_free(tex_back);
	tex_icon = tex_back = NULL;
	icon_is_disc = false;
	flip_t = flip_target = 0;
	icon_for = idx;
	tex_icon = art_load(idx, "ICO", 256);
	tex_back = art_load(idx, "COV2", 300);
	if (tex_icon) {
		/* round disc art has see-through corners; a square icon doesn't */
		const unsigned char *px = (const unsigned char *)tex_icon->Mem;
		int w = tex_icon->Width, h = tex_icon->Height;
		icon_is_disc = w >= 48 && px[(1 * w + 1) * 4 + 3] < 8 && px[((h - 2) * w + (w - 2)) * 4 + 3] < 8;
	}
}

/* a DVD, spinning: silver rings, a moving sheen and the game's icon */
static void draw_disc(float cx, float cy, float r, float ang, u8 a) {
	gfx_ellipse(cx + 3, cy + 4, r, r, WITH_ALPHA(0x000000FF, a / 4));
	if (tex_icon && icon_is_disc) {
		/* the game's real disc art, spinning */
		gfx_tex_rot(tex_icon, cx, cy, r * 2, r * 2, ang, WITH_ALPHA(0xFFFFFFFF, a));
		return;
	}
	gfx_ellipse(cx, cy, r, r, WITH_ALPHA(0xC9CDD8FF, a));
	gfx_ellipse(cx, cy, r * 0.97f, r * 0.97f, WITH_ALPHA(0xA9B0C2FF, a));
	/* rainbow-ish sheen that turns with the disc */
	float rad = ang * (float)M_PI / 180;
	for (int k = 0; k < 2; k++) {
		float t = rad + k * (float)M_PI;
		float w = 0.38f;
		rgba c = k ? 0xB9E4FF70u : 0xFFE4F270u;
		for (int s = 0; s < 6; s++) {
			float a0 = t - w + 2 * w * s / 6, a1 = t - w + 2 * w * (s + 1) / 6;
			gfx_tri(cx, cy, cx + cosf(a0) * r * 0.95f, cy + sinf(a0) * r * 0.95f, cx + cosf(a1) * r * 0.95f,
			        cy + sinf(a1) * r * 0.95f, WITH_ALPHA(c, 0), WITH_ALPHA(c, (u8)((c & 0xFF) * a / 255)),
			        WITH_ALPHA(c, (u8)((c & 0xFF) * a / 255)));
		}
	}
	gfx_ellipse(cx, cy, r * 0.40f, r * 0.40f, WITH_ALPHA(0xE6E9F0FF, a));
	if (tex_icon) gfx_tex_rot(tex_icon, cx, cy, r * 0.62f, r * 0.62f, ang, WITH_ALPHA(0xFFFFFFFF, a));
	gfx_ellipse(cx, cy, r * 0.16f, r * 0.16f, WITH_ALPHA(0x8A92A8FF, a));
	gfx_ellipse(cx, cy, r * 0.10f, r * 0.10f, WITH_ALPHA(0x0B0F1EFF, a));
}

static float button_box(float x, float y, float w, Btn b, const char *label, rgba top, rgba bot, u8 a) {
	gfx_round_rect(x, y, w, 34, 17, WITH_ALPHA(top, a), WITH_ALPHA(bot, a));
	float tw = text_width(label, 17) + btn_width(b) + 8;
	float bx = x + (w - tw) / 2;
	draw_btn(b, bx, y + 17);
	text_draw(bx + btn_width(b) + 8, y + 7, label, 17, WITH_ALPHA(C_TEXT, a), ALIGN_LEFT);
	return w;
}

static void draw_prompt(void) {
	Game *g = games_get(sel);
	if (!g) return;
	float e = 1 - (1 - prompt_t) * (1 - prompt_t);
	u8 a = (u8)(255 * e);
	gfx_rect(0, 0, screen_w, screen_h, WITH_ALPHA(0x040713FF, (u8)(0xD0 * e)));
	float cx = 162, cy = 206;
	for (int i = 0; i < 4; i++) gfx_ellipse(cx, cy, 180 - i * 36, 140 - i * 28, WITH_ALPHA(C_ACCENT, (u8)(0x10 * e)));

	float ch = 248 + 16 * e, cw = ch * 0.71f;
	float bob = sinf(anim * 0.05f) * 6;
	float sh = 1 - 0.25f * (bob + 6) / 12;
	gfx_ellipse(cx, cy + ch / 2 + 16, cw * 0.48f * sh, 9 * sh, WITH_ALPHA(0x000000FF, (u8)(a * 0.35f)));
	/* the disc slides halfway out from behind the case, spinning */
	float dr = cw * 0.46f;
	draw_disc(cx + cw * 0.5f * e, cy + bob - 6, dr, disc_angle, a);
	/* Triangle turns the case round to show the back cover */
	float turn = fabsf(cosf(flip_t * (float)M_PI));
	float fw = cw * (turn < 0.02f ? 0.02f : turn);
	if (flip_t < 0.5f) draw_game_case(sel, cx - fw / 2, cy - ch / 2 + bob - 6, fw, ch, a);
	else draw_case(tex_back, cx - fw / 2, cy - ch / 2 + bob - 6, fw, ch, WITH_ALPHA(0xFFFFFFFF, a));

	float tx = 370, tw = screen_w - tx - 30;
	float ty = 90 + (1 - e) * 20;
	/* long names step the text down until the whole name fits in 3 lines */
	static int title_size = 22, title_for = -1;
	if (title_for != sel) {
		title_for = sel;
		static const int sizes[] = { 22, 20, 18, 16, 15 };
		for (int k = 0; k < 5; k++) {
			bool wide;
			title_size = sizes[k];
			if (text_wrap_count(g->title, title_size, tw, &wide) <= 3 && !wide) break;
		}
	}
	int lines = text_draw_wrapped(tx, ty, g->title, title_size, WITH_ALPHA(C_TEXT, a), tw, 3);
	float y = ty + lines * title_size * 1.25f + 12;
	float pw = text_width(g->id, 14) + 20;
	gfx_round_rect(tx, y, pw, 24, 12, WITH_ALPHA(C_ACCENT_DK, a), WITH_ALPHA(C_ACCENT_DK, a));
	text_draw(tx + 10, y + 4, g->id, 14, WITH_ALPHA(C_TEXT, a), ALIGN_LEFT);
	y += 34;
	char where[96];
	static bool where_neutrino = false;
	if (where_for != sel) { where_for = sel; where_neutrino = wants_neutrino(g); }
	snprintf(where, sizeof(where), "%s  -  starts with %s", games_device_name(g), where_neutrino ? "Neutrino" : "OPL");
	text_draw_fit(tx, y, where, 13, WITH_ALPHA(C_TEXT_DIM, a), ALIGN_LEFT, tw);

	float by = 286, bw = (tw - 12) / 2;
	button_box(tx, by, bw, B_CROSS, "Start", 0x3FD066FFu, 0x22983FFFu, a);
	button_box(tx + bw + 12, by, bw, B_CIRCLE, "Back", 0x5A6694FFu, 0x343E70FFu, a);
}

/* ---- message and credits --------------------------------------------------- */
static void draw_message(void) {
	gfx_rect(0, 0, screen_w, screen_h, 0x040713C0u);
	float pw = 500, ph = 170, px = (screen_w - pw) / 2, py = 120;
	gfx_round_rect(px - 2, py - 2, pw + 4, ph + 4, 18, C_ACCENT, C_ACCENT_DK);
	gfx_round_rect(px, py, pw, ph, 16, C_PANEL_TOP, C_PANEL_BOT);
	text_draw_wrapped(px + 28, py + 28, message, 17, C_TEXT, pw - 56, 5);
}

static const char *CREDITS[] = {
	"#TStation " VERSION,
	"A cover-art launcher for PS2 games on the internal hard drive.",
	"",
	"#Open PS2 Loader",
	"TStation has OPL built in and starts your games with it. OPL is by",
	"Ifcaro, jimmikaelkael and the ps2homebrew contributors",
	"(Academic Free License 3.0).",
	"",
	"#NHDDL",
	"The hard drive game list and MemCard PRO 2 game ID code are based on",
	"NHDDL by pcm720 (Academic Free License 3.0).",
	"",
	"#MMCE",
	"MemCard PRO 2 / SD2PSX game IDs use the MMCE protocol and mmceman",
	"by the ps2-mmce team (bbsan2k, Sicle, nox and others).",
	"",
	"#Libraries",
	"PS2SDK and gsKit by the ps2dev team, FreeType, libpng,",
	"libjpeg-turbo and zlib.",
	"",
	"#Font",
	"Liberation Sans (SIL Open Font License 1.1).",
	"",
	"#Cover art",
	"Covers are read from OPL's ART folder on your hard drive.",
};
#define CREDITS_N (int)(sizeof(CREDITS) / sizeof(CREDITS[0]))
static float credits_scroll = 0, credits_target = 0;

static void draw_credits(void) {
	gfx_rect(0, 0, screen_w, screen_h, 0x040713E0u);
	float px = 40, py = 30, pw = screen_w - 80, ph = 360;
	gfx_round_rect(px - 2, py - 2, pw + 4, ph + 4, 18, C_ACCENT, C_ACCENT_DK);
	gfx_round_rect(px, py, pw, ph, 16, C_PANEL_TOP, C_PANEL_BOT);
	float top = py + 16, h = ph - 32;
	float total = 0;
	for (int i = 0; i < CREDITS_N; i++) total += CREDITS[i][0] == '#' ? 26 : 20;
	float maxs = total > h ? total - h : 0;
	credits_target = clampf(credits_target, 0, maxs);
	credits_scroll += (credits_target - credits_scroll) * 0.3f;
	gfx_scissor(px, top, pw, h);
	float y = top - credits_scroll;
	for (int i = 0; i < CREDITS_N; i++) {
		const char *s = CREDITS[i];
		if (s[0] == '#') { text_draw(px + 24, y + 4, s + 1, 18, C_ACCENT, ALIGN_LEFT); y += 26; }
		else { if (*s) text_draw(px + 24, y, s, 14, C_TEXT, ALIGN_LEFT); y += 20; }
	}
	gfx_scissor_reset();
	if (maxs > 0) {
		float th = clampf(h * h / total, 20, h), ty = top + (h - th) * credits_scroll / maxs;
		gfx_round_rect(px + pw - 14, top, 4, h, 2, 0xFFFFFF20u, 0xFFFFFF20u);
		gfx_round_rect(px + pw - 14, ty, 4, th, 2, C_ACCENT, C_ACCENT);
	}
}

/* ---- top bar and hints ---------------------------------------------------- */
static void draw_chrome(void) {
	/* logo */
	float lw = text_width("T", 18) + text_width("Station", 18);
	text_draw(screen_w / 2 - lw / 2, 10, "T", 18, C_ACCENT, ALIGN_LEFT);
	text_draw(screen_w / 2 - lw / 2 + text_width("T", 18), 10, "Station", 18, WITH_ALPHA(C_TEXT, 0xC8), ALIGN_LEFT);
	char buf[32];
	snprintf(buf, sizeof(buf), "%d / %d", games_count() ? sel + 1 : 0, games_count());
	text_draw(screen_w - 24, 14, buf, 13, C_TEXT_DIM, ALIGN_RIGHT);

	float cy = screen_h - 22;
	gfx_grad_v(0, screen_h - 46, screen_w, 46, WITH_ALPHA(C_BG_BOT, 0), WITH_ALPHA(C_BG_BOT, 0xE0));
	float x = 20;
	if (settings_active()) {
		if (keyboard_active()) {
			x = hint(x, cy, B_CROSS, "Type");
			x = hint(x, cy, B_SQUARE, "Delete");
			x = hint(x, cy, B_TRIANGLE, "Space");
			x = hint(x, cy, B_START, "Done");
			hint(x, cy, B_CIRCLE, "Cancel");
		} else if (!confirm_active()) {
			x = hint(x, cy, B_LEFTRIGHT, "Change");
			x = hint(x, cy, B_CROSS, "Select");
			hint(x, cy, B_CIRCLE, "Back");
		}
		return;
	}
	if (mode == MODE_PROMPT) {
		x = hint(x, cy, B_CROSS, "Start");
		x = hint(x, cy, B_SQUARE, "Game settings");
		if (tex_back) x = hint(x, cy, B_TRIANGLE, flip_target > 0.5f ? "Front" : "Back cover");
		hint(x, cy, B_CIRCLE, "Back");
		return;
	}
	if (mode == MODE_MESSAGE || mode == MODE_CREDITS) {
		hint(x, cy, B_CIRCLE, "Close");
		return;
	}
	x = hint(x, cy, B_CROSS, "Select");
	x = hint(x, cy, B_TRIANGLE, "View");
	x = hint(x, cy, B_SQUARE, "Game settings");
	x = hint(x, cy, B_L1, "");
	x -= 12;
	x = hint(x, cy, B_R1, "Letter");
	x = hint(x, cy, B_SELECT, "Random");
	hint(x, cy, B_START, "Menu");
}

/* ---- input ---------------------------------------------------------------- */
typedef struct { int dx, dy; } Move;
static int hold_x = 0, hold_y = 0;

static bool pulse(int *h) {
	(*h)++;
	if (*h == 1) return true;
	if (*h < 18) return false;
	int rate = *h > 90 ? 2 : 5;
	return (*h - 18) % rate == 0;
}

static Move read_move(const PadInput *in) {
	static int sx = 0, sy = 0;
	int ex = sx ? 25 : 60, ey = sy ? 25 : 60;
	sx = in->lx < -ex ? -1 : in->lx > ex ? 1 : 0;
	sy = in->ly < -ey ? -1 : in->ly > ey ? 1 : 0;
	int dx = sx, dy = sy;
	if (in->held & PAD_LEFT) dx = -1;
	if (in->held & PAD_RIGHT) dx = 1;
	if (in->held & PAD_UP) dy = -1;
	if (in->held & PAD_DOWN) dy = 1;
	Move m = { 0, 0 };
	if (dx) { if (pulse(&hold_x)) m.dx = dx; } else hold_x = 0;
	if (dy) { if (pulse(&hold_y)) m.dy = dy; } else hold_y = 0;
	return m;
}

static char first_letter(int i) {
	Game *g = games_get(i);
	if (!g) return 0;
	char c = g->sort_key[0];
	return (c >= 'a' && c <= 'z') ? c : '#';
}

static void set_sel(int s) {
	int n = games_count();
	if (n == 0) { sel = 0; return; }
	if (s < 0) s = 0;
	if (s >= n) s = n - 1;
	if (s != sel) sel_frames = 0;
	sel = s;
}

static void save_state(void) {
	Game *g = games_get(sel);
	if (!*state_path) return;
	FILE *f = fopen(state_path, "wb");
	if (!f) return;
	static Game none;
	if (!g) g = &none;
	fprintf(f, "last=%s\nview=%d\nvideo=%s\nusb=%d\nmmce=%d\n", g->id, (int)view, ts_video_480p ? "480p" : "480i",
	        ts_dev_usb, ts_dev_mmce);
	fclose(f);
}

static void load_state(void) {
	FILE *f = fopen(state_path, "rb");
	if (!f) return;
	char line[128];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "last=", 5)) snprintf(last_id, sizeof(last_id), "%s", line + 5);
		if (!strncmp(line, "video=", 6)) ts_video_480p = !strcmp(line + 6, "480p");
		if (!strncmp(line, "usb=", 4)) ts_dev_usb = atoi(line + 4) != 0;
		if (!strncmp(line, "mmce=", 5)) ts_dev_mmce = atoi(line + 5) != 0;
		if (!strncmp(line, "view=", 5)) { int v = atoi(line + 5); if (v >= 0 && v < VIEW_COUNT) view = v; }
	}
	fclose(f);
}

/* the per-game loader choice, kept in the game's OPL settings file */
static bool wants_neutrino(const Game *g) {
	if (g->dev == DEV_MMCE) return true;
	static Cfg c;
	char path[220];
	snprintf(path, sizeof(path), "%sCFG/%s.cfg", games_root(g), g->id);
	if (!cfg_load(&c, path)) return false;
	const char *v = cfg_get(&c, "$TStationLoader");
	return v && !strcmp(v, "neutrino");
}

static void start_selected(void) {
	Game *g = games_get(sel);
	if (!g) return;
	bool neutrino = wants_neutrino(g);
	if (neutrino && !*neutrino_path) {
		snprintf(message, sizeof(message),
		         "Neutrino wasn't found. Put Neutrino's folder on the MemCard PRO 2 as /neutrino/ (with neutrino.elf), or set neutrino= in tstation.cfg.");
		mode = MODE_MESSAGE;
		return;
	}
	if (!neutrino && !*opl_path) {
		snprintf(message, sizeof(message),
		         "OPL wasn't found. Copy OPL's ELF next to TStation as OPNPS2LD.ELF, or set opl= in tstation.cfg.");
		mode = MODE_MESSAGE;
		return;
	}
	save_state();
	covers_free_all();
	/* a last frame while OPL loads */
	gfx_begin(C_BG_BOT);
	draw_background();
	text_draw(screen_w / 2, screen_h / 2 - 20, g->title, 20, C_TEXT, ALIGN_CENTER);
	text_draw(screen_w / 2, screen_h / 2 + 12, "Starting...", 15, C_TEXT_DIM, ALIGN_CENTER);
	gfx_end();
	pad_close();
	if (g->dev == DEV_MMCE) launch_neutrino_game(g->id, g->path, "mmce");
	else if (g->dev == DEV_USB) {
		if (neutrino) launch_neutrino_game(g->id, g->path, "usb");
		else launch_usb_game(g->id, g->file, g->cd);
	} else {
		if (neutrino) launch_neutrino_hdl(g->id, g->partition);
		else launch_game(g->id, g->lba);
	}
	/* only here if loading failed */
	pad_init();
	snprintf(message, sizeof(message), "Couldn't start %s", neutrino ? neutrino_path : opl_path);
	mode = MODE_MESSAGE;
}

static void update(const PadInput *in) {
	anim++;
	sel_frames++;
	text_frame();
	int n = games_count();
	disc_angle += 3.0f;
	flip_t += clampf((flip_target - flip_t) * 0.18f, -0.06f, 0.06f);
	if (disc_angle >= 360) disc_angle -= 360;

	if (settings_active()) {
		settings_update(in);
		where_for = -1;
		goto animate;
	}
	switch (mode) {
	case MODE_MESSAGE:
		if (in->down & (PAD_CIRCLE | PAD_CROSS | PAD_START)) mode = MODE_BROWSE;
		break;
	case MODE_CREDITS:
		if (in->down & (PAD_CIRCLE | PAD_CROSS | PAD_START)) mode = MODE_BROWSE;
		if (in->held & PAD_DOWN || in->ly > 60) credits_target += 4;
		if (in->held & PAD_UP || in->ly < -60) credits_target -= 4;
		break;
	case MODE_PROMPT:
		load_icon(sel);
		if (prompt_t < 1) prompt_t = clampf(prompt_t + 0.1f, 0, 1);
		if (in->down & PAD_CIRCLE) mode = MODE_BROWSE;
		else if (in->down & PAD_SQUARE) settings_open_game(sel);
		else if (in->down & PAD_TRIANGLE && tex_back) flip_target = flip_target > 0.5f ? 0 : 1;
		else if (in->down & PAD_CROSS && prompt_t > 0.5f) start_selected();
		break;
	case MODE_BROWSE: {
		if (in->down & PAD_START) { settings_open_main(); break; }
		if (n == 0) break;
		if (in->down & PAD_TRIANGLE) { view = (view + 1) % VIEW_COUNT; hl_ready = false; save_state(); }
		if (in->down & PAD_CROSS) { mode = MODE_PROMPT; prompt_t = 0; break; }
		if (in->down & PAD_SQUARE) { settings_open_game(sel); break; }
		if (in->down & PAD_SELECT && n > 1) {
			int r;
			do r = rand() % n; while (r == sel);
			set_sel(r);
		}
		if (in->down & (PAD_L1 | PAD_R1)) {
			char cur = first_letter(sel);
			if (in->down & PAD_R1) {
				int i = sel;
				while (i < n - 1 && first_letter(i) == cur) i++;
				set_sel(i);
			} else {
				int i = sel;
				if (i > 0 && first_letter(i - 1) != cur) i--;
				char c = first_letter(i);
				while (i > 0 && first_letter(i - 1) == c) i--;
				set_sel(i);
			}
		}
		Move m = read_move(in);
		if (view == VIEW_GRID) {
			if (m.dx) set_sel(sel + m.dx);
			if (m.dy) {
				/* while held, one row at a time so the glide keeps up */
				if (hold_y <= 1 || anim - grid_step_tick >= 5) {
					int s = sel + m.dy * GRID_COLS;
					if (s >= 0 && s < n) set_sel(s);
					else if (m.dy > 0 && sel / GRID_COLS < (n - 1) / GRID_COLS) set_sel(n - 1);
					grid_step_tick = anim;
				}
			}
		} else if (view == VIEW_LIST) {
			if (m.dy) set_sel(sel + m.dy);
			if (m.dx) set_sel(sel + m.dx * (LIST_ROWS - 1));
		} else {
			if (m.dx) set_sel(sel + m.dx);
			if (m.dy) set_sel(sel + m.dy * 5);
		}
		break;
	}
	}

animate:;
	/* animations */
	float d = sel - car_pos;
	car_pos += clampf(d * 0.2f, -0.6f, 0.6f);
	if (fabsf(d) < 0.002f) car_pos = sel;
	update_grid_scroll();
	update_list_scroll();

	/* which covers to keep loaded */
	int lo, hi;
	if (view == VIEW_GRID) { lo = ((int)grid_scroll - 1) * GRID_COLS; hi = lo + (GRID_ROWS + 3) * GRID_COLS; }
	else if (view == VIEW_LIST) { lo = sel - 3; hi = sel + 3; }
	else { lo = sel - 6; hi = sel + 6; }
	covers_update(sel, lo, hi);
}

static void draw(void) {
	gfx_begin(C_BG_BOT);
	draw_background();
	if (games_count() == 0) {
		text_draw(screen_w / 2, 170, "No games found", 22, C_TEXT, ALIGN_CENTER);
		text_draw(screen_w / 2, 204, "TStation lists HDLoader games on the internal hard drive.", 14, C_TEXT_DIM, ALIGN_CENTER);
	} else if (view == VIEW_CAROUSEL) draw_carousel();
	else if (view == VIEW_GRID) draw_grid();
	else draw_list();
	if (mode == MODE_PROMPT) draw_prompt();
	if (mode == MODE_CREDITS) draw_credits();
	if (settings_active()) settings_draw();
	if (mode == MODE_MESSAGE) draw_message();
	draw_chrome();
	gfx_end();
}

/* ---- what the settings screens ask for -------------------------------------------- */
static void hook_games_changed(int keep) {
	covers_init();
	icon_for = -1;
	int n = games_count();
	sel = -1;
	set_sel(keep < 0 ? 0 : keep >= n ? n - 1 : keep);
	car_pos = sel < 0 ? 0 : sel;
	if (n == 0) { sel = 0; mode = MODE_BROWSE; }
	else if (mode == MODE_PROMPT && keep >= n) mode = MODE_BROWSE;
}
static void hook_message(const char *m) { snprintf(message, sizeof(message), "%s", m); mode = MODE_MESSAGE; }
static void hook_credits(void) { mode = MODE_CREDITS; credits_scroll = credits_target = 0; }
static void hook_tstation(void) { save_state(); }
static void hook_exit(void) {
	save_state();
	covers_free_all();
	gfx_begin(C_BG_BOT);
	draw_background();
	gfx_end();
	pad_close();
	launch_exit(cfg_exit);
	pad_init();
	snprintf(message, sizeof(message), "Couldn't start %s", cfg_exit);
	mode = MODE_MESSAGE;
}

static void hook_launch_elf(const char *path, const char *title) {
	save_state();
	covers_free_all();
	gfx_begin(C_BG_BOT);
	draw_background();
	text_draw(screen_w / 2, screen_h / 2 - 20, title, 20, C_TEXT, ALIGN_CENTER);
	text_draw(screen_w / 2, screen_h / 2 + 12, "Starting...", 15, C_TEXT_DIM, ALIGN_CENTER);
	gfx_end();
	pad_close();
	launch_elf(path);
	pad_init();
	snprintf(message, sizeof(message), "Couldn't start %s", path);
	mode = MODE_MESSAGE;
}

static void read_config(void) {
	char path[300];
	const char *dirs[2] = { home_dir, opl_root };
	for (int k = 0; k < 2; k++) {
		if (!*dirs[k]) continue;
		snprintf(path, sizeof(path), "%ststation.cfg", dirs[k]);
		FILE *f = fopen(path, "rb");
		if (!f) continue;
		char line[256];
		while (fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\r\n")] = 0;
			if (!strncmp(line, "opl=", 4)) snprintf(cfg_opl, sizeof(cfg_opl), "%s", line + 4);
			if (!strncmp(line, "neutrino=", 9)) snprintf(cfg_neutrino, sizeof(cfg_neutrino), "%s", line + 9);
			if (!strncmp(line, "exit=", 5)) snprintf(cfg_exit, sizeof(cfg_exit), "%s", line + 5);
			if (!strncmp(line, "video=", 6)) cfg_480p = !strcmp(line + 6, "480p");
		}
		fclose(f);
		break;
	}
}

static void fatal_screen(const char *msg) {
	for (;;) {
		gfx_begin(C_BG_BOT);
		draw_background();
		text_draw(screen_w / 2, 160, "TStation couldn't start", 22, C_TEXT, ALIGN_CENTER);
		text_draw(screen_w / 2, 200, msg, 15, C_TEXT_DIM, ALIGN_CENTER);
		gfx_end();
	}
}

int main(int argc, char *argv[]) {
	char err[160] = "";
	bool ok = system_init(argc > 0 ? argv[0] : "", err, sizeof(err));
	if (ok) {
		read_config();
		snprintf(state_path, sizeof(state_path), "%sTSTATION.txt", opl_root);
		load_state();
	}
	gfx_init(cfg_480p || ts_video_480p);
	text_init(font_ttf, size_font_ttf);
	if (!ok) fatal_screen(err);

	if (ts_dev_usb) {
		gfx_begin(C_BG_BOT);
		draw_background();
		text_draw(screen_w / 2, screen_h / 2 - 10, "Looking for a USB drive...", 16, C_TEXT_DIM, ALIGN_CENTER);
		gfx_end();
		system_load_usb();
	}
	gfx_begin(C_BG_BOT);
	draw_background();
	text_draw(screen_w / 2, screen_h / 2 - 10, "Reading games...", 16, C_TEXT_DIM, ALIGN_CENTER);
	gfx_end();
	games_scan(ts_dev_usb, ts_dev_mmce);
	covers_init();
	launch_find_opl(cfg_opl);
	launch_find_neutrino(cfg_neutrino);
	if (*last_id) { int i = games_find_id(last_id); if (i >= 0) sel = i; }
	car_pos = sel;
	settings_hooks.games_changed = hook_games_changed;
	settings_hooks.show_message = hook_message;
	settings_hooks.show_credits = hook_credits;
	settings_hooks.launch_elf = hook_launch_elf;
	settings_hooks.tstation_changed = hook_tstation;
	settings_hooks.exit_app = hook_exit;
	srand(*(volatile unsigned *)0x10000000);   /* timer 0 count */

	pad_init();
	PadInput in;
	for (;;) {
		pad_read(&in);
		update(&in);
		draw();
	}
	return 0;
}
