#include "covers.h"

#include "games.h"
#include "image.h"
#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <timer.h>

/* Cover art comes from OPL's own ART folder: ART/<game ID>_COV.png or .jpg */

#define KEEP_MARGIN 24
#define FADE_FRAMES 8

enum { C_UNLOADED = 0, C_LOADED, C_MISSING };

typedef struct {
	unsigned char state;
	GSTEXTURE *tex;
	GSTEXTURE *spine;   /* ART/<ID>_LAB: the case's spine label */
	unsigned loaded_at;
} Cover;

static Cover *covers = NULL;
static int n = 0;
static unsigned tick = 0;

void covers_free_all(void);

void covers_init(void) {
	if (covers) { covers_free_all(); free(covers); covers = NULL; }
	n = games_count();
	covers = calloc(n ? n : 1, sizeof(Cover));
}

/* looks in the game's own device first, then the hard drive's OPL folder */
GSTEXTURE *art_load(int i, const char *kind, int max_h) {
	Game *g = games_get(i);
	if (!g) return NULL;
	char base[200];
	snprintf(base, sizeof(base), "%sART/%s_%s", games_root(g), g->id, kind);
	GSTEXTURE *t = image_load(base, max_h);
	if (!t && g->dev != DEV_HDD) {
		snprintf(base, sizeof(base), "%sART/%s_%s", opl_root, g->id, kind);
		t = image_load(base, max_h);
	}
	return t;
}

static void load(int i) {
	covers[i].tex = art_load(i, "COV", 300);
	covers[i].spine = art_load(i, "LAB", 300);
	covers[i].state = (covers[i].tex || covers[i].spine) ? C_LOADED : C_MISSING;
	covers[i].loaded_at = tick;
}

void covers_update(int focus, int lo, int hi) {
	if (!covers) return;
	tick++;
	for (int i = 0; i < n; i++)
		if (covers[i].state == C_LOADED && (i < lo - KEEP_MARGIN || i > hi + KEEP_MARGIN)) {
			gfx_tex_free(covers[i].tex);
			gfx_tex_free(covers[i].spine);
			covers[i].tex = covers[i].spine = NULL;
			covers[i].state = C_UNLOADED;
		}
	if (lo < 0) lo = 0;
	if (hi >= n) hi = n - 1;
	/* nearest first, one per frame so the screen keeps moving */
	int span = hi - lo + 1;
	for (int k = 0; k < span * 2 + 1; k++) {
		int i = focus + (k + 1) / 2 * ((k & 1) ? 1 : -1);
		if (i < lo || i > hi) continue;
		if (covers[i].state == C_UNLOADED) { load(i); return; }
	}
}

GSTEXTURE *covers_get_spine(int i) {
	if (!covers || i < 0 || i >= n || covers[i].state != C_LOADED) return NULL;
	return covers[i].spine;
}

GSTEXTURE *covers_get(int i, float *fade) {
	if (!covers || i < 0 || i >= n || covers[i].state != C_LOADED) { if (fade) *fade = 0; return NULL; }
	if (fade) {
		float f = (float)(tick - covers[i].loaded_at) / FADE_FRAMES;
		*fade = f > 1 ? 1 : f;
	}
	return covers[i].tex;
}

void covers_free_all(void) {
	for (int i = 0; i < n; i++) {
		if (covers[i].state == C_LOADED) { gfx_tex_free(covers[i].tex); gfx_tex_free(covers[i].spine); }
		covers[i].tex = covers[i].spine = NULL;
		covers[i].state = C_UNLOADED;
	}
}
