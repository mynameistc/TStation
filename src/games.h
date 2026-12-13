#ifndef TSTATION_GAMES_H
#define TSTATION_GAMES_H

typedef struct {
	char title[161];
	char id[16];         /* startup name, e.g. "SLUS_209.46": OPL's game ID */
	char partition[40];  /* APA partition name */
	unsigned lba;        /* sector of the HDL header: OPL's "start sector" */
	char sort_key[161];
} Game;

int games_scan(void);          /* HDLoader games on the internal drive */
int games_count(void);
Game *games_get(int i);
int games_find_id(const char *id);
int games_rename(int i, const char *title);   /* 0 on success */
int games_delete(int i);                      /* removes the partition */

#endif
