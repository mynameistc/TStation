#include "image.h"

#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <turbojpeg.h>

static unsigned char *read_all(const char *path, long *len) {
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *buf = NULL;
	if (n > 0 && n < 4 * 1024 * 1024 && (buf = malloc(n))) {
		if (fread(buf, 1, n, f) != (size_t)n) { free(buf); buf = NULL; }
	}
	fclose(f);
	*len = n;
	return buf;
}

/* shrinks very large art so it doesn't eat memory (box filter) */
static unsigned char *shrink(unsigned char *px, int *w, int *h, int max_h) {
	if (*h <= max_h) return px;
	int nh = max_h, nw = (int)((long)*w * nh / *h);
	if (nw < 1) nw = 1;
	unsigned char *out = malloc(nw * nh * 4);
	if (!out) return px;
	for (int y = 0; y < nh; y++) {
		int y0 = y * *h / nh, y1 = (y + 1) * *h / nh;
		if (y1 <= y0) y1 = y0 + 1;
		for (int x = 0; x < nw; x++) {
			int x0 = x * *w / nw, x1 = (x + 1) * *w / nw;
			if (x1 <= x0) x1 = x0 + 1;
			unsigned s[4] = {0, 0, 0, 0}, n = 0;
			for (int yy = y0; yy < y1; yy++)
				for (int xx = x0; xx < x1; xx++, n++)
					for (int c = 0; c < 4; c++) s[c] += px[(yy * *w + xx) * 4 + c];
			for (int c = 0; c < 4; c++) out[(y * nw + x) * 4 + c] = s[c] / n;
		}
	}
	free(px);
	*w = nw;
	*h = nh;
	return out;
}

static unsigned char *decode_png(unsigned char *data, long len, int *w, int *h) {
	png_image img;
	memset(&img, 0, sizeof(img));
	img.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_memory(&img, data, len)) return NULL;
	img.format = PNG_FORMAT_RGBA;
	unsigned char *px = malloc(PNG_IMAGE_SIZE(img));
	if (!px) { png_image_free(&img); return NULL; }
	if (!png_image_finish_read(&img, NULL, px, 0, NULL)) { free(px); return NULL; }
	*w = img.width;
	*h = img.height;
	return px;
}

static unsigned char *decode_jpg(unsigned char *data, long len, int *w, int *h) {
	tjhandle tj = tjInitDecompress();
	if (!tj) return NULL;
	int sub, cs;
	unsigned char *px = NULL;
	if (!tjDecompressHeader3(tj, data, len, w, h, &sub, &cs) && *w > 0 && *h > 0) {
		px = malloc(*w * *h * 4);
		if (px && tjDecompress2(tj, data, len, px, *w, 0, *h, TJPF_RGBA, TJFLAG_FASTDCT)) { free(px); px = NULL; }
	}
	tjDestroy(tj);
	return px;
}

GSTEXTURE *image_load(const char *base, int max_h) {
	static const char *ext[] = { ".png", ".jpg", ".PNG", ".JPG" };
	char path[300];
	for (int i = 0; i < 4; i++) {
		snprintf(path, sizeof(path), "%s%s", base, ext[i]);
		long len = 0;
		unsigned char *data = read_all(path, &len);
		if (!data) continue;
		int w = 0, h = 0;
		unsigned char *px = (i & 1) ? decode_jpg(data, len, &w, &h) : decode_png(data, len, &w, &h);
		free(data);
		if (!px) continue;
		px = shrink(px, &w, &h, max_h);
		GSTEXTURE *t = gfx_tex_from_rgba(w, h, px);
		free(px);
		if (t) return t;
	}
	return NULL;
}

GSTEXTURE *image_load_png_memory(const unsigned char *data, int len) {
	int w = 0, h = 0;
	unsigned char *px = decode_png((unsigned char *)data, len, &w, &h);
	if (!px) return NULL;
	GSTEXTURE *t = gfx_tex_from_rgba(w, h, px);
	free(px);
	return t;
}
