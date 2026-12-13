#ifndef TSTATION_LAUNCH_H
#define TSTATION_LAUNCH_H

#include <stdbool.h>

extern char opl_path[256];
extern char neutrino_path[256];
bool launch_find_neutrino(const char *configured);
int launch_usb_game(const char *id, const char *file, int cd);
int launch_neutrino_game(const char *id, const char *iso_path, const char *bsd);
int launch_neutrino_hdl(const char *id, const char *partition);

bool launch_find_opl(const char *configured);
void launch_send_game_id(const char *id);
/* only return on failure */
int launch_game(const char *id, unsigned lba);
int launch_opl_menu(void);
int launch_elf(const char *path);
void launch_exit(const char *exit_path);

#endif
