#include "text.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdlib.h>
#include <string.h>

/* Each string is rendered once with FreeType into a white texture, then drawn
 * tinted. Entries are reused until they age out. */

#define CACHE_SIZE 256
#define KEY_MAX    160

typedef struct {
	char key[KEY_MAX];
	int size;
	GSTEXTURE *tex;
	int w, h;          /* pixels */
	unsigned last;
	bool used;
} Entry;

static FT_Library ft;
static FT_Face face;
static bool ready = false;
static Entry cache[CACHE_SIZE];
static unsigned frame = 0;

bool text_init(const void *ttf, int ttf_size) {
	if (FT_Init_FreeType(&ft)) return false;
	if (FT_New_Memory_Face(ft, ttf, ttf_size, 0, &face)) return false;
	ready = true;
	return true;
}

void text_frame(void) { frame++; }

static unsigned utf8_next(const char **p) {
	const unsigned char *s = (const unsigned char *)*p;
	unsigned c = *s++;
	if (c >= 0xC0 && (*s & 0xC0) == 0x80) {
		if (c < 0xE0) { c = ((c & 0x1F) << 6) | (*s++ & 0x3F); }
		else if (c < 0xF0 && (s[1] & 0xC0) == 0x80) { c = ((c & 0x0F) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F); s += 2; }
	}
	*p = (const char *)s;
	return c;
}

static Entry *render(const char *s, int size) {
	if (!ready || !s || !*s) return NULL;
	Entry *free_slot = NULL, *oldest = NULL;
	for (int i = 0; i < CACHE_SIZE; i++) {
		Entry *e = &cache[i];
		if (e->used && e->size == size && !strncmp(e->key, s, KEY_MAX - 1)) {
			e->last = frame;
			return e;
		}
		if (!e->used) { if (!free_slot) free_slot = e; }
		else if (!oldest || e->last < oldest->last) oldest = e;
	}
	Entry *e = free_slot ? free_slot : oldest;
	/* never reuse a texture already drawn this frame: the GS hasn't drawn it yet */
	if (!free_slot && oldest->last == frame) return NULL;
	if (e->used) { gfx_tex_free(e->tex); e->tex = NULL; e->used = false; }

	FT_Set_Pixel_Sizes(face, 0, size);
	int asc = face->size->metrics.ascender >> 6, desc = -(face->size->metrics.descender >> 6);
	int h = asc + desc + 2;

	/* measure */
	int w = 0;
	for (const char *p = s; *p;) {
		unsigned c = utf8_next(&p);
		if (FT_Load_Char(face, c, FT_LOAD_DEFAULT)) continue;
		w += face->glyph->advance.x >> 6;
	}
	w += 2;
	if (w > 1000) w = 1000;   /* GS textures top out at 1024 */

	unsigned char *px = calloc(w * h, 4);
	if (!px) return NULL;
	for (int i = 0; i < w * h; i++) { px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 0xFF; }
	int pen = 1;
	for (const char *p = s; *p;) {
		unsigned c = utf8_next(&p);
		if (FT_Load_Char(face, c, FT_LOAD_RENDER)) continue;
		FT_GlyphSlot g = face->glyph;
		int gx = pen + g->bitmap_left, gy = 1 + asc - g->bitmap_top;
		for (unsigned row = 0; row < g->bitmap.rows; row++) {
			int y = gy + row;
			if (y < 0 || y >= h) continue;
			for (unsigned col = 0; col < g->bitmap.width; col++) {
				int x = gx + col;
				if (x < 0 || x >= w) continue;
				unsigned char v = g->bitmap.buffer[row * g->bitmap.pitch + col];
				unsigned char *d = &px[(y * w + x) * 4 + 3];
				if (v > *d) *d = v;
			}
		}
		pen += g->advance.x >> 6;
		if (pen >= w) break;
	}
	e->tex = gfx_tex_from_rgba(w, h, px);
	free(px);
	if (!e->tex) return NULL;
	strncpy(e->key, s, KEY_MAX - 1);
	e->key[KEY_MAX - 1] = 0;
	e->size = size;
	e->w = w;
	e->h = h;
	e->last = frame;
	e->used = true;
	return e;
}

float text_width(const char *s, int size) {
	Entry *e = render(s, size);
	return e ? e->w - 2 : 0;
}

static void draw_entry(Entry *e, float x, float y, float scale, rgba color, int align) {
	float w = e->w * scale, h = e->h * scale;
	if (align == ALIGN_CENTER) x -= w / 2;
	else if (align == ALIGN_RIGHT) x -= w;
	gfx_tex(e->tex, x - scale, y - scale, w, h, color);
}

void text_draw(float x, float y, const char *s, int size, rgba color, int align) {
	Entry *e = render(s, size);
	if (e) draw_entry(e, x, y, 1, color, align);
}

void text_draw_fit(float x, float y, const char *s, int size, rgba color, int align, float max_w) {
	Entry *e = render(s, size);
	if (!e) return;
	float w = e->w - 2;
	if (w <= max_w) { draw_entry(e, x, y, 1, color, align); return; }
	if (w * 0.85f <= max_w) {
		float sc = max_w / w;
		draw_entry(e, x, y + (1 - sc) * size * 0.5f, sc, color, align);
		return;
	}
	/* cut it down and add "..." */
	char buf[KEY_MAX];
	strncpy(buf, s, KEY_MAX - 4);
	buf[KEY_MAX - 4] = 0;
	int n = strlen(buf);
	while (n > 1) {
		n--;
		while (n > 1 && buf[n - 1] == ' ') n--;
		buf[n] = 0;
		char tmp[KEY_MAX];
		snprintf(tmp, sizeof(tmp), "%s...", buf);
		if (text_width(tmp, size) <= max_w) { text_draw(x, y, tmp, size, color, align); return; }
		/* jump faster through long titles */
		if (n > 12) n -= 2;
	}
}

int text_draw_wrapped(float x, float y, const char *s, int size, rgba color, float max_w, int max_lines) {
	char line[KEY_MAX], word[KEY_MAX];
	int lines = 0;
	line[0] = 0;
	const char *p = s;
	float lh = size * 1.25f;
	while (*p && lines < max_lines) {
		while (*p == ' ') p++;
		int n = 0;
		while (p[n] && p[n] != ' ' && n < KEY_MAX - 1) n++;
		memcpy(word, p, n);
		word[n] = 0;
		p += n;
		char tryl[KEY_MAX];
		snprintf(tryl, sizeof(tryl), "%s%s%s", line, *line ? " " : "", word);
		if (*line && text_width(tryl, size) > max_w) {
			if (lines == max_lines - 1) {
				snprintf(tryl, sizeof(tryl), "%s %s%s", line, word, p);
				text_draw_fit(x, y + lines * lh, tryl, size, color, ALIGN_LEFT, max_w);
				return lines + 1;
			}
			text_draw(x, y + lines * lh, line, size, color, ALIGN_LEFT);
			lines++;
			strncpy(line, word, KEY_MAX - 1);
			line[KEY_MAX - 1] = 0;
		} else {
			strncpy(line, tryl, KEY_MAX - 1);
			line[KEY_MAX - 1] = 0;
		}
	}
	if (*line && lines < max_lines) {
		text_draw_fit(x, y + lines * lh, line, size, color, ALIGN_LEFT, max_w);
		lines++;
	}
	return lines;
}

/* How many lines s takes when wrapped to max_w, and whether any one word is too wide. */
int text_wrap_count(const char *s, int size, float max_w, bool *word_too_wide) {
	char line[KEY_MAX], word[KEY_MAX], tryl[KEY_MAX];
	int lines = 0;
	line[0] = 0;
	if (word_too_wide) *word_too_wide = false;
	const char *p = s;
	while (*p) {
		while (*p == ' ') p++;
		int n = 0;
		while (p[n] && p[n] != ' ' && n < KEY_MAX - 1) n++;
		if (!n) break;
		memcpy(word, p, n);
		word[n] = 0;
		p += n;
		if (word_too_wide && text_width(word, size) > max_w) *word_too_wide = true;
		snprintf(tryl, sizeof(tryl), "%s%s%s", line, *line ? " " : "", word);
		if (*line && text_width(tryl, size) > max_w) {
			lines++;
			snprintf(line, sizeof(line), "%s", word);
		} else snprintf(line, sizeof(line), "%s", tryl);
	}
	if (*line) lines++;
	return lines;
}

void text_draw_marquee(float x, float y, const char *s, int size, rgba color, int align, float max_w, int frames) {
	Entry *e = render(s, size);
	if (!e) return;
	float w = e->w - 2;
	if (w <= max_w) { draw_entry(e, x, y, 1, color, align); return; }
	/* hold, scroll to the end, hold, jump back */
	const int hold = 75;
	const float speed = 0.8f;
	float travel = w - max_w;
	int scroll = (int)(travel / speed);
	int cycle = hold + scroll + hold;
	int t = frames % cycle;
	float off = t < hold ? 0 : t < hold + scroll ? (t - hold) * speed : travel;
	float left = align == ALIGN_CENTER ? x - max_w / 2 : align == ALIGN_RIGHT ? x - max_w : x;
	gfx_scissor(left, y - 4, max_w, size * 1.6f);
	draw_entry(e, left - off, y, 1, color, ALIGN_LEFT);
	gfx_scissor_reset();
}
