#ifndef TSTATION_TEXT_H
#define TSTATION_TEXT_H

#include "gfx.h"

enum { ALIGN_LEFT = 0, ALIGN_CENTER, ALIGN_RIGHT };

bool text_init(const void *ttf, int ttf_size);
void text_frame(void);   /* call once per frame (cache ageing) */
float text_width(const char *s, int size);
void text_draw(float x, float y, const char *s, int size, rgba color, int align);
/* shrinks a little, then ends in "..." to fit max_w */
void text_draw_fit(float x, float y, const char *s, int size, rgba color, int align, float max_w);
/* returns the number of lines drawn */
int text_wrap_count(const char *s, int size, float max_w, bool *word_too_wide);
int text_draw_wrapped(float x, float y, const char *s, int size, rgba color, float max_w, int max_lines);
/* scrolls text that doesn't fit, after holding still for a moment; frames = time shown */
void text_draw_marquee(float x, float y, const char *s, int size, rgba color, int align, float max_w, int frames);

#endif
