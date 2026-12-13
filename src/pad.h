#ifndef TSTATION_PAD_H
#define TSTATION_PAD_H

#include <libpad.h>

typedef struct {
	unsigned held, down;   /* PAD_* button bits */
	int lx, ly;            /* left stick, -128..127 (0 when digital) */
} PadInput;

static inline int abs_i(int v) { return v < 0 ? -v : v; }

void pad_init(void);
void pad_close(void);
void pad_read(PadInput *in);

#endif
