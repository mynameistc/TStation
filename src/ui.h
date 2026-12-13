#ifndef TSTATION_UI_H
#define TSTATION_UI_H

#include "gfx.h"

/* ---- theme ---------------------------------------------------------------- */
#define C_BG_TOP     0x172556FFu
#define C_BG_BOT     0x060A1CFFu
#define C_ACCENT     0x4D86FFFFu
#define C_ACCENT_DK  0x1E3A8CFFu
#define C_TEXT       0xF2F5FFFFu
#define C_TEXT_DIM   0xA6B1D8FFu
#define C_PANEL_TOP  0x23336EFFu
#define C_PANEL_BOT  0x111A3DFFu
#define C_CASE       0x15161BFFu
#define C_CASE_EDGE  0x34363FFFu

typedef enum { B_CROSS, B_CIRCLE, B_TRIANGLE, B_SQUARE, B_L1, B_R1, B_START, B_SELECT, B_LEFTRIGHT } Btn;

float btn_width(Btn b);
void draw_btn(Btn b, float x, float cy);
/* draws [button] label and returns the x after it */
float hint(float x, float cy, Btn b, const char *label);
void draw_panel(float x, float y, float w, float h);

#endif
