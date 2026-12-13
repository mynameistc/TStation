#ifndef TSTATION_SETTINGS_H
#define TSTATION_SETTINGS_H

#include <stdbool.h>

#include "pad.h"

/* Things main.c does when a settings screen asks */
typedef struct {
	void (*games_changed)(int keep_index);   /* after rename/delete */
	void (*show_message)(const char *msg);
	void (*show_credits)(void);
	void (*launch_elf)(const char *path, const char *title);
	void (*tstation_changed)(void);           /* TStation's own options */
	void (*exit_app)(void);                   /* back to the FreeMcBoot menu */
} SettingsHooks;

extern SettingsHooks settings_hooks;

/* TStation's own options (saved with its state file) */
extern int ts_video_480p;
extern int ts_dev_usb, ts_dev_mmce;

void settings_open_game(int game_index);
void settings_open_main(void);
bool settings_active(void);
void settings_update(const PadInput *in);
void settings_draw(void);

#endif
