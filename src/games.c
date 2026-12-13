/* Finds HDLoader-format games on the internal hard drive.
 * The HDL header layout and partition walk follow NHDDL's hdl.c
 * (https://github.com/pcm720/nhddl, Academic Free License 3.0), which is
 * itself based on hdlfs.irx. */
#include "games.h"

#include <ctype.h>
#include <hdd-ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tamtypes.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

#define HDL_GAME_DATA_OFFSET 0x100000
#define HDL_FS_MAGIC 0x1337
#define MAX_GAMES 1024

typedef struct {
	u32 checksum;  /* 0xdeadfeed */
	u32 magic;
	char gamename[160];
	u8 hdl_compat_flags, ops2l_compat_flags, dma_type, dma_mode;
	char startup[60];
	u32 layer1_start;
	u32 discType;
	int num_partitions;
} __attribute__((packed)) HDLHeader;

static Game *games = NULL;
static int count = 0;

static void make_sort_key(Game *g) {
	const char *t = g->title;
	if (!strncasecmp(t, "the ", 4)) t += 4;
	int i = 0;
	for (; t[i] && i < (int)sizeof(g->sort_key) - 1; i++) g->sort_key[i] = tolower((unsigned char)t[i]);
	g->sort_key[i] = 0;
}

static int cmp(const void *a, const void *b) {
	return strcmp(((const Game *)a)->sort_key, ((const Game *)b)->sort_key);
}

int games_scan(void) {
	free(games);
	games = calloc(MAX_GAMES, sizeof(Game));
	count = 0;
	if (!games) return 0;

	static u8 buf[1024] __attribute__((aligned(64)));
	int fd = fileXioDopen("hdd0:");
	if (fd < 0) return 0;
	iox_dirent_t d;
	memset(&d, 0, sizeof(d));
	while (fileXioDread(fd, &d) > 0 && count < MAX_GAMES) {
		if (d.stat.mode != HDL_FS_MAGIC || (d.stat.attr & APA_FLAG_SUB)) continue;
		u32 lba = d.stat.private_5 + (HDL_GAME_DATA_OFFSET + 4096) / 512;
		hddAtaTransfer_t *args = (hddAtaTransfer_t *)buf;
		args->lba = lba;
		args->size = 2;
		if (fileXioDevctl("hdd0:", HDIOC_READSECTOR, args, sizeof(hddAtaTransfer_t), buf, 1024) != 0) continue;
		HDLHeader *h = (HDLHeader *)buf;
		if (h->checksum != 0xdeadfeed) continue;
		Game *g = &games[count++];
		snprintf(g->title, sizeof(g->title), "%s", h->gamename);
		snprintf(g->id, sizeof(g->id), "%s", h->startup);
		snprintf(g->partition, sizeof(g->partition), "%s", d.name);
		g->lba = lba;
		if (!*g->title) snprintf(g->title, sizeof(g->title), "%s", g->id);
		make_sort_key(g);
	}
	fileXioDclose(fd);
	qsort(games, count, sizeof(Game), cmp);
	return count;
}

int games_count(void) { return count; }
Game *games_get(int i) { return (i >= 0 && i < count) ? &games[i] : NULL; }

int games_find_id(const char *id) {
	for (int i = 0; i < count; i++)
		if (!strcmp(games[i].id, id)) return i;
	return -1;
}
