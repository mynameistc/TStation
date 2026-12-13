#ifndef TSTATION_GFX_H
#define TSTATION_GFX_H

#include <gsKit.h>
#include <stdbool.h>

/* Colors are 0xRRGGBBAA with 0xFF = opaque, like the GameCube version. */
typedef unsigned int rgba;

#define WITH_ALPHA(c, a) (((c) & 0xFFFFFF00u) | ((a) & 0xFF))

extern GSGLOBAL *gs;
extern int screen_w, screen_h;

void gfx_init(bool progressive);
void gfx_begin(rgba clear);
void gfx_end(void);

void gfx_rect(float x, float y, float w, float h, rgba c);
void gfx_grad_v(float x, float y, float w, float h, rgba top, rgba bot);
void gfx_quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4,
              rgba c1, rgba c2, rgba c3, rgba c4);
void gfx_tri(float x1, float y1, float x2, float y2, float x3, float y3, rgba c1, rgba c2, rgba c3);
void gfx_round_rect(float x, float y, float w, float h, float r, rgba top, rgba bot);
void gfx_ellipse(float cx, float cy, float rx, float ry, rgba c);
void gfx_line(float x1, float y1, float x2, float y2, float width, rgba c);

GSTEXTURE *gfx_tex_from_rgba(int w, int h, const unsigned char *rgba_pixels);
void gfx_tex_free(GSTEXTURE *t);
/* draws texture area (u0,v0)-(u1,v1) in texels into the box */
void gfx_tex_uv(GSTEXTURE *t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, rgba c);
void gfx_tex(GSTEXTURE *t, float x, float y, float w, float h, rgba c);
/* corners: top-left, top-right, bottom-left, bottom-right */
void gfx_tex_quad(GSTEXTURE *t, const float xy[8], const float uv[8], rgba c);
/* texture rotated by deg about the box centre */
void gfx_tex_rot(GSTEXTURE *t, float cx, float cy, float w, float h, float deg, rgba c);

void gfx_scissor(float x, float y, float w, float h);
void gfx_scissor_reset(void);

rgba lerp_color(rgba a, rgba b, float t);

#endif
