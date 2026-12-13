#ifndef TSTATION_COVERS_H
#define TSTATION_COVERS_H

#include "gfx.h"

void covers_init(void);
/* loads covers in [lo, hi] (nearest to focus first, one per frame) and frees far ones */
void covers_update(int focus, int lo, int hi);
/* NULL until loaded; fade goes 0..1 just after loading */
GSTEXTURE *covers_get(int i, float *fade);
void covers_free_all(void);
GSTEXTURE *covers_get_spine(int i);
/* ART/<ID>_<kind> (COV, COV2, LAB, ICO...), png or jpg */
GSTEXTURE *art_load(int i, const char *kind, int max_h);

#endif
