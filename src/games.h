#ifndef TSTATION_GAMES_H
#define TSTATION_GAMES_H

#include <stdbool.h>

enum { DEV_HDD = 0, DEV_USB, DEV_MMCE };

typedef struct {
	char title[161];
	char id[16];         /* startup name, e.g. "SLUS_209.46": OPL's game ID */
	int dev;             /* DEV_* */
	/* hard drive (HDLoader) */
	char partition[40];  /* APA partition name */
	unsigned lba;        /* sector of the HDL header: OPL's "start sector" */
	/* USB / MemCard PRO 2 (ISO files) */
	char path[200];      /* full path, e.g. "mass0:/DVD/Game.iso" */
	char file[160];      /* file name with extension */
	char root[16];       /* device root with ART/CFG/VMC, e.g. "mass0:/" */
	int cd;              /* 1 if it's in the CD folder */
	char sort_key[161];
} Game;

/* HDLoader games on the internal drive, plus ISOs on USB and MemCard PRO 2 cards */
int games_scan(bool usb, bool mmce);
const char *games_root(const Game *g);   /* where its ART/CFG/VMC folders are */
const char *games_device_name(const Game *g);
int games_count(void);
Game *games_get(int i);
int games_find_id(const char *id);
int games_rename(int i, const char *title);   /* 0 on success */
int games_delete(int i);                      /* removes the partition or ISO file */

#endif
