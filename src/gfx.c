#include "gfx.h"

#include <dmaKit.h>
#include <gsToolkit.h>
#include <malloc.h>
#include <math.h>
#include <string.h>

GSGLOBAL *gs = NULL;
int screen_w = 640, screen_h = 448;

/* GS colours: flat shapes use 0..255 per channel; alpha 0x80 is opaque. */
static inline u64 col_prim(rgba c) {
	return GS_SETREG_RGBAQ((c >> 24) & 0xFF, (c >> 16) & 0xFF, (c >> 8) & 0xFF, ((c & 0xFF) + 1) >> 1, 0);
}
/* textures are modulated: 0x80 leaves a channel as it is */
static inline u64 col_tex(rgba c) {
	return GS_SETREG_RGBAQ((((c >> 24) & 0xFF) + 1) >> 1, (((c >> 16) & 0xFF) + 1) >> 1,
	                       (((c >> 8) & 0xFF) + 1) >> 1, ((c & 0xFF) + 1) >> 1, 0);
}

rgba lerp_color(rgba a, rgba b, float t) {
	if (t <= 0) return a;
	if (t >= 1) return b;
	rgba out = 0;
	for (int s = 0; s < 32; s += 8) {
		int ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
		out |= (rgba)(ca + (cb - ca) * t + 0.5f) << s;
	}
	return out;
}

void gfx_init(bool progressive) {
	gs = gsKit_init_global();
	if (progressive) {
		gs->Mode = GS_MODE_DTV_480P;
		gs->Interlace = GS_NONINTERLACED;
		gs->Field = GS_FRAME;
		gs->Width = 640;
		gs->Height = 448;
	}
	gs->PSM = GS_PSM_CT24;
	gs->PSMZ = GS_PSMZ_16S;
	gs->ZBuffering = GS_SETTING_OFF;
	gs->DoubleBuffering = GS_SETTING_ON;
	gs->PrimAlphaEnable = GS_SETTING_ON;
	gs->Dithering = GS_SETTING_OFF;

	dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
	dmaKit_chan_init(DMA_CHANNEL_GIF);

	gsKit_init_screen(gs);
	gsKit_TexManager_init(gs);
	gsKit_mode_switch(gs, GS_ONESHOT);
	gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
	gsKit_set_clamp(gs, GS_CMODE_CLAMP);
	gsKit_set_test(gs, GS_ZTEST_OFF);
	screen_w = gs->Width;
	screen_h = gs->Height;
}

void gfx_begin(rgba clear) {
	gsKit_clear(gs, col_prim(clear | 0xFF));
	gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
}

void gfx_end(void) {
	gsKit_queue_exec(gs);
	gsKit_sync_flip(gs);
	gsKit_TexManager_nextFrame(gs);
}

void gfx_rect(float x, float y, float w, float h, rgba c) {
	if (w <= 0 || h <= 0 || !(c & 0xFF)) return;
	gsKit_prim_sprite(gs, x, y, x + w, y + h, 1, col_prim(c));
}

void gfx_quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4,
              rgba c1, rgba c2, rgba c3, rgba c4) {
	gsKit_prim_quad_gouraud_3d(gs, x1, y1, 1, x2, y2, 1, x3, y3, 1, x4, y4, 1,
	                           col_prim(c1), col_prim(c2), col_prim(c3), col_prim(c4));
}

void gfx_grad_v(float x, float y, float w, float h, rgba top, rgba bot) {
	if (w <= 0 || h <= 0) return;
	gfx_quad(x, y, x + w, y, x, y + h, x + w, y + h, top, top, bot, bot);
}

void gfx_tri(float x1, float y1, float x2, float y2, float x3, float y3, rgba c1, rgba c2, rgba c3) {
	gsKit_prim_triangle_gouraud_3d(gs, x1, y1, 1, x2, y2, 1, x3, y3, 1, col_prim(c1), col_prim(c2), col_prim(c3));
}

/* corner fan for rounded rectangles: colour follows y between top and bottom */
static void corner(float cx, float cy, float r, float a0, float y0, float h, rgba top, rgba bot) {
	const int seg = 6;
	rgba cc = lerp_color(top, bot, (cy - y0) / h);
	for (int i = 0; i < seg; i++) {
		float t0 = a0 + (float)M_PI / 2 * i / seg, t1 = a0 + (float)M_PI / 2 * (i + 1) / seg;
		float xa = cx + cosf(t0) * r, ya = cy + sinf(t0) * r;
		float xb = cx + cosf(t1) * r, yb = cy + sinf(t1) * r;
		gfx_tri(cx, cy, xa, ya, xb, yb, cc, lerp_color(top, bot, (ya - y0) / h), lerp_color(top, bot, (yb - y0) / h));
	}
}

void gfx_round_rect(float x, float y, float w, float h, float r, rgba top, rgba bot) {
	if (w <= 0 || h <= 0) return;
	if (r > w / 2) r = w / 2;
	if (r > h / 2) r = h / 2;
	if (r < 1) { gfx_grad_v(x, y, w, h, top, bot); return; }
	rgba t2 = lerp_color(top, bot, r / h), b2 = lerp_color(top, bot, 1 - r / h);
	gfx_grad_v(x, y + r, w, h - 2 * r, t2, b2);           /* middle band */
	gfx_grad_v(x + r, y, w - 2 * r, r, top, t2);           /* top strip */
	gfx_grad_v(x + r, y + h - r, w - 2 * r, r, b2, bot);   /* bottom strip */
	corner(x + r, y + r, r, (float)M_PI, y, h, top, bot);
	corner(x + w - r, y + r, r, (float)M_PI * 1.5f, y, h, top, bot);
	corner(x + w - r, y + h - r, r, 0, y, h, top, bot);
	corner(x + r, y + h - r, r, (float)M_PI * 0.5f, y, h, top, bot);
}

void gfx_ellipse(float cx, float cy, float rx, float ry, rgba c) {
	if (rx <= 0 || ry <= 0 || !(c & 0xFF)) return;
	int seg = rx + ry > 120 ? 40 : 24;
	u64 gc = col_prim(c);
	for (int i = 0; i < seg; i++) {
		float t0 = 2 * (float)M_PI * i / seg, t1 = 2 * (float)M_PI * (i + 1) / seg;
		gsKit_prim_triangle_gouraud_3d(gs, cx, cy, 1, cx + cosf(t0) * rx, cy + sinf(t0) * ry, 1,
		                               cx + cosf(t1) * rx, cy + sinf(t1) * ry, 1, gc, gc, gc);
	}
}

void gfx_line(float x1, float y1, float x2, float y2, float width, rgba c) {
	float dx = x2 - x1, dy = y2 - y1, l = sqrtf(dx * dx + dy * dy);
	if (l < 0.01f) return;
	float nx = -dy / l * width / 2, ny = dx / l * width / 2;
	gfx_quad(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x1 - nx, y1 - ny, x2 - nx, y2 - ny, c, c, c, c);
}

GSTEXTURE *gfx_tex_from_rgba(int w, int h, const unsigned char *px) {
	GSTEXTURE *t = calloc(1, sizeof(GSTEXTURE));
	if (!t) return NULL;
	t->Width = w;
	t->Height = h;
	t->PSM = GS_PSM_CT32;
	t->Filter = GS_FILTER_LINEAR;
	t->Mem = memalign(128, gsKit_texture_size_ee(w, h, GS_PSM_CT32));
	if (!t->Mem) { free(t); return NULL; }
	unsigned char *d = (unsigned char *)t->Mem;
	for (int i = 0; i < w * h; i++) {
		d[i * 4 + 0] = px[i * 4 + 0];
		d[i * 4 + 1] = px[i * 4 + 1];
		d[i * 4 + 2] = px[i * 4 + 2];
		d[i * 4 + 3] = (px[i * 4 + 3] + 1) >> 1;   /* GS alpha: 0x80 = opaque */
	}
	t->Vram = 0;
	return t;
}

void gfx_tex_free(GSTEXTURE *t) {
	if (!t) return;
	gsKit_TexManager_free(gs, t);
	free(t->Mem);
	free(t);
}

void gfx_tex_uv(GSTEXTURE *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, rgba c) {
	if (!t || w <= 0 || h <= 0 || !(c & 0xFF)) return;
	gsKit_TexManager_bind(gs, t);
	gsKit_prim_sprite_texture_3d(gs, t, x, y, 1, u0, v0, x + w, y + h, 1, u1, v1, col_tex(c));
}

void gfx_tex(GSTEXTURE *t, float x, float y, float w, float h, rgba c) {
	if (!t) return;
	gfx_tex_uv(t, x, y, w, h, 0, 0, t->Width, t->Height, c);
}

void gfx_tex_quad(GSTEXTURE *t, const float xy[8], const float uv[8], rgba c) {
	if (!t || !(c & 0xFF)) return;
	gsKit_TexManager_bind(gs, t);
	gsKit_prim_quad_texture_3d(gs, t,
		xy[0], xy[1], 1, uv[0], uv[1],
		xy[2], xy[3], 1, uv[2], uv[3],
		xy[4], xy[5], 1, uv[4], uv[5],
		xy[6], xy[7], 1, uv[6], uv[7], col_tex(c));
}

void gfx_tex_rot(GSTEXTURE *t, float cx, float cy, float w, float h, float deg, rgba c) {
	if (!t) return;
	float a = deg * (float)M_PI / 180, ca = cosf(a), sa = sinf(a);
	float hx = w / 2, hy = h / 2;
	float pts[4][2] = { {-hx, -hy}, {hx, -hy}, {-hx, hy}, {hx, hy} };
	float xy[8];
	for (int i = 0; i < 4; i++) {
		xy[i * 2] = cx + pts[i][0] * ca - pts[i][1] * sa;
		xy[i * 2 + 1] = cy + pts[i][0] * sa + pts[i][1] * ca;
	}
	float W = t->Width, H = t->Height;
	float uv[8] = { 0, 0, W, 0, 0, H, W, H };
	gfx_tex_quad(t, xy, uv, c);
}

void gfx_scissor(float x, float y, float w, float h) {
	int x0 = x < 0 ? 0 : (int)x, y0 = y < 0 ? 0 : (int)y;
	int x1 = (int)(x + w) - 1, y1 = (int)(y + h) - 1;
	if (x1 > screen_w - 1) x1 = screen_w - 1;
	if (y1 > screen_h - 1) y1 = screen_h - 1;
	if (x1 < x0) x1 = x0;
	if (y1 < y0) y1 = y0;
	gsKit_set_scissor(gs, GS_SETREG_SCISSOR(x0, x1, y0, y1));
}

void gfx_scissor_reset(void) {
	gsKit_set_scissor(gs, GS_SCISSOR_RESET);
}
