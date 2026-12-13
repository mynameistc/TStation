#include "pad.h"

#include <kernel.h>
#include <libpad.h>
#include <string.h>

static unsigned char pad_buf[2][256] __attribute__((aligned(64)));
static unsigned prev = 0;
static int mode_set[2] = {0, 0};

void pad_init(void) {
	padInit(0);
	padPortOpen(0, 0, pad_buf[0]);
	padPortOpen(1, 0, pad_buf[1]);
}

void pad_close(void) {
	padPortClose(0, 0);
	padPortClose(1, 0);
	padEnd();
}

static unsigned read_port(int port, int *lx, int *ly) {
	int st = padGetState(port, 0);
	if (st != PAD_STATE_STABLE && st != PAD_STATE_FINDCTP1) return 0;
	if (!mode_set[port] && st == PAD_STATE_STABLE) {
		/* turn on the analog sticks where there are any */
		padSetMainMode(port, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_UNLOCK);
		mode_set[port] = 1;
	}
	struct padButtonStatus b;
	if (padRead(port, 0, &b) == 0) return 0;
	unsigned btn = 0xFFFF ^ b.btns;
	if ((b.mode >> 4) == 0x7) {   /* analog */
		int x = b.ljoy_h - 128, y = b.ljoy_v - 128;
		if (abs_i(x) > abs_i(*lx)) *lx = x;
		if (abs_i(y) > abs_i(*ly)) *ly = y;
	}
	return btn;
}

void pad_read(PadInput *in) {
	int lx = 0, ly = 0;
	unsigned held = read_port(0, &lx, &ly) | read_port(1, &lx, &ly);
	in->held = held;
	in->down = held & ~prev;
	in->lx = lx;
	in->ly = ly;
	prev = held;
}
