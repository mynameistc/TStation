#ifndef TSTATION_IMAGE_H
#define TSTATION_IMAGE_H

#include "gfx.h"

/* Loads base + ".png" or ".jpg"; art taller than max_h is shrunk. */
GSTEXTURE *image_load(const char *base, int max_h);
GSTEXTURE *image_load_png_memory(const unsigned char *data, int len);

#endif
