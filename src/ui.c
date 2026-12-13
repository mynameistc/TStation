#include "ui.h"

#include "text.h"

/* ---- PS button glyphs for the hint bar ------------------------------------ */

float btn_width(Btn b) {
	switch (b) {
	case B_L1: case B_R1: return 26;
	case B_START: case B_SELECT: return 40;
	case B_LEFTRIGHT: return 30;
	default: return 18;
	}
}

void draw_btn(Btn b, float x, float cy) {
	float r = 9, cx = x + r;
	if (b <= B_SQUARE) {
		gfx_ellipse(cx, cy, r, r, 0x0E1222FFu);
		gfx_ellipse(cx, cy, r - 1.5f, r - 1.5f, 0x2A3150FFu);
		float s = 4.2f;
		switch (b) {
		case B_CROSS:
			gfx_line(cx - s, cy - s, cx + s, cy + s, 1.8f, 0x8DB4FFFFu);
			gfx_line(cx - s, cy + s, cx + s, cy - s, 1.8f, 0x8DB4FFFFu);
			break;
		case B_CIRCLE:
			gfx_ellipse(cx, cy, s + 0.6f, s + 0.6f, 0xFF6F7AFFu);
			gfx_ellipse(cx, cy, s - 1.2f, s - 1.2f, 0x2A3150FFu);
			break;
		case B_TRIANGLE:
			gfx_line(cx, cy - s - 0.5f, cx - s - 0.5f, cy + s * 0.7f, 1.7f, 0x5EE6AFFFu);
			gfx_line(cx - s - 0.5f, cy + s * 0.7f, cx + s + 0.5f, cy + s * 0.7f, 1.7f, 0x5EE6AFFFu);
			gfx_line(cx + s + 0.5f, cy + s * 0.7f, cx, cy - s - 0.5f, 1.7f, 0x5EE6AFFFu);
			break;
		default:
			gfx_line(cx - s, cy - s, cx + s, cy - s, 1.7f, 0xF59AD8FFu);
			gfx_line(cx + s, cy - s, cx + s, cy + s, 1.7f, 0xF59AD8FFu);
			gfx_line(cx + s, cy + s, cx - s, cy + s, 1.7f, 0xF59AD8FFu);
			gfx_line(cx - s, cy + s, cx - s, cy - s, 1.7f, 0xF59AD8FFu);
			break;
		}
		return;
	}
	float w = btn_width(b);
	const char *lab = b == B_L1 ? "L1" : b == B_R1 ? "R1" : b == B_START ? "START" : b == B_SELECT ? "SELECT" : "< >";
	gfx_round_rect(x, cy - 8, w, 16, 8, 0x2A3150FFu, 0x161B30FFu);
	text_draw(x + w / 2, cy - 8, lab, 11, C_TEXT, ALIGN_CENTER);
}

/* draws [button] label, returns the x after it */
float hint(float x, float cy, Btn b, const char *label) {
	draw_btn(b, x, cy);
	x += btn_width(b) + 5;
	text_draw(x, cy - 8, label, 14, C_TEXT_DIM, ALIGN_LEFT);
	return x + text_width(label, 14) + 16;
}


void draw_panel(float x, float y, float w, float h) {
	gfx_round_rect(x - 2, y - 2, w + 4, h + 4, 18, C_ACCENT, C_ACCENT_DK);
	gfx_round_rect(x, y, w, h, 16, C_PANEL_TOP, C_PANEL_BOT);
}
