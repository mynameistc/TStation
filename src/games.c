/* Finds HDLoader-format games on the internal hard drive.
 * The HDL header layout and partition walk follow NHDDL's hdl.c
 * (https://github.com/pcm720/nhddl, Academic Free License 3.0), which is
 * itself based on hdlfs.irx. */
#include "games.h"
#include "system.h"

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

/* ---- ISO files ---------------------------------------------------------------
 * The game ID comes from an OPL-style file name ("SLUS_209.46.Title.iso") or
 * from SYSTEM.CNF inside the ISO (as NHDDL's title_id.c does). */

static int read_sector(FILE *f, unsigned lba, u8 *buf) {
	if (fseek(f, (long)lba * 2048, SEEK_SET) != 0) return -1;
	return fread(buf, 1, 2048, f) == 2048 ? 0 : -1;
}

static u32 le32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }

static bool iso_title_id(const char *path, char *id, int idlen) {
	static u8 sec[2048] __attribute__((aligned(64)));
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	bool ok = false;
	if (read_sector(f, 16, sec) == 0 && sec[0] == 1 && !memcmp(sec + 1, "CD001", 5)) {
		u32 root = le32(sec + 0x9c + 2), rlen = le32(sec + 0x9c + 10);
		for (u32 s = 0; s * 2048 < rlen && s < 8 && !ok; s++) {
			if (read_sector(f, root + s, sec)) break;
			int pos = 0;
			while (pos < 2048 - 34) {
				int len = sec[pos];
				if (!len) break;
				int nl = sec[pos + 32];
				if (nl >= 10 && !memcmp(sec + pos + 33, "SYSTEM.CNF", 10)) {
					u32 lba = le32(sec + pos + 2), size = le32(sec + pos + 10);
					static u8 cnf[2049];
					if (size > 2048) size = 2048;
					if (read_sector(f, lba, cnf) == 0) {
						cnf[size] = 0;
						char *b = strstr((char *)cnf, "BOOT2");
						char *c = b ? strstr(b, "cdrom0:") : NULL;
						if (c) {
							c += 7;
							while (*c == '\\' || *c == '/') c++;
							int n = 0;
							while (c[n] && c[n] != ';' && c[n] != '\r' && c[n] != '\n' && n < idlen - 1) n++;
							snprintf(id, idlen, "%.*s", n, c);
							ok = n > 0;
						}
					}
					break;
				}
				pos += len;
			}
		}
	}
	fclose(f);
	return ok;
}

/* "SLUS_209.46.Title" -> id + title (OPL's old naming) */
static bool split_old_name(const char *name, char *id, int idlen, char *title, int tlen) {
	if (strlen(name) < 13 || name[4] != '_' || name[8] != '.' || name[11] != '.') return false;
	snprintf(id, idlen, "%.11s", name);
	snprintf(title, tlen, "%s", name + 12);
	return true;
}

static void scan_iso_dir(const char *root, const char *sub, int dev, int cd) {
	char dir[64];
	snprintf(dir, sizeof(dir), "%s%s", root, sub);
	int fd = fileXioDopen(dir);
	if (fd < 0) return;
	iox_dirent_t d;
	while (fileXioDread(fd, &d) > 0 && count < MAX_GAMES) {
		int l = strlen(d.name);
		if (l < 5 || d.name[0] == '.') continue;
		const char *ext = d.name + l - 4;
		if (strcasecmp(ext, ".iso") && (dev != DEV_USB || strcasecmp(ext, ".zso"))) continue;
		Game *g = &games[count];
		memset(g, 0, sizeof(*g));
		g->dev = dev;
		g->cd = cd;
		snprintf(g->root, sizeof(g->root), "%s", root);
		snprintf(g->file, sizeof(g->file), "%s", d.name);
		snprintf(g->path, sizeof(g->path), "%s/%s", dir, d.name);
		char base[160];
		snprintf(base, sizeof(base), "%.*s", l - 4, d.name);
		if (!split_old_name(base, g->id, sizeof(g->id), g->title, sizeof(g->title))) {
			snprintf(g->title, sizeof(g->title), "%s", base);
			if (!iso_title_id(g->path, g->id, sizeof(g->id))) continue;
		}
		make_sort_key(g);
		count++;
	}
	fileXioDclose(fd);
}

const char *games_root(const Game *g) { return g->dev == DEV_HDD ? opl_root : g->root; }

const char *games_device_name(const Game *g) {
	return g->dev == DEV_USB ? "USB" : g->dev == DEV_MMCE ? "MemCard PRO 2" : "Hard drive";
}

int games_scan(bool usb, bool mmce) {
	free(games);
	games = calloc(MAX_GAMES, sizeof(Game));
	count = 0;
	if (!games) return 0;

	static u8 buf[1024] __attribute__((aligned(64)));
	int fd = fileXioDopen("hdd0:");
	iox_dirent_t d;
	memset(&d, 0, sizeof(d));
	while (fd >= 0 && fileXioDread(fd, &d) > 0 && count < MAX_GAMES) {
		if (d.stat.mode != HDL_FS_MAGIC || (d.stat.attr & APA_FLAG_SUB)) continue;
		u32 lba = d.stat.private_5 + (HDL_GAME_DATA_OFFSET + 4096) / 512;
		hddAtaTransfer_t *args = (hddAtaTransfer_t *)buf;
		args->lba = lba;
		args->size = 2;
		if (fileXioDevctl("hdd0:", HDIOC_READSECTOR, args, sizeof(hddAtaTransfer_t), buf, 1024) != 0) continue;
		HDLHeader *h = (HDLHeader *)buf;
		if (h->checksum != 0xdeadfeed) continue;
		Game *g = &games[count++];
		g->dev = DEV_HDD;
		snprintf(g->title, sizeof(g->title), "%s", h->gamename);
		snprintf(g->id, sizeof(g->id), "%s", h->startup);
		snprintf(g->partition, sizeof(g->partition), "%s", d.name);
		g->lba = lba;
		if (!*g->title) snprintf(g->title, sizeof(g->title), "%s", g->id);
		make_sort_key(g);
	}
	if (fd >= 0) fileXioDclose(fd);
	if (usb) { scan_iso_dir("mass0:/", "DVD", DEV_USB, 0); scan_iso_dir("mass0:/", "CD", DEV_USB, 1); }
	if (mmce)
		for (int p = 0; p < 2; p++) {
			char r[8];
			snprintf(r, sizeof(r), "mmce%d:/", p);
			scan_iso_dir(r, "DVD", DEV_MMCE, 0);
			scan_iso_dir(r, "CD", DEV_MMCE, 1);
		}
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

static int rename_file(Game *g, const char *title) {
	char nf[160], np[200], old_id[16], t[161];
	const char *ext = g->file + strlen(g->file) - 4;
	bool old = split_old_name(g->file, old_id, sizeof(old_id), t, sizeof(t));
	if (old) snprintf(nf, sizeof(nf), "%s.%s%s", g->id, title, ext);
	else snprintf(nf, sizeof(nf), "%s%s", title, ext);
	char dir[200];
	snprintf(dir, sizeof(dir), "%s", g->path);
	char *sl = strrchr(dir, '/');
	if (!sl) return -1;
	sl[1] = 0;
	snprintf(np, sizeof(np), "%s%s", dir, nf);
	if (fileXioRename(g->path, np) < 0) return -1;
	snprintf(g->file, sizeof(g->file), "%s", nf);
	snprintf(g->path, sizeof(g->path), "%s", np);
	return 0;
}

int games_rename(int i, const char *title) {
	Game *g = games_get(i);
	if (!g) return -1;
	if (g->dev != DEV_HDD) {
		if (rename_file(g, title)) return -1;
		snprintf(g->title, sizeof(g->title), "%s", title);
		make_sort_key(g);
		qsort(games, count, sizeof(Game), cmp);
		return 0;
	}
	static u8 buf[sizeof(hddAtaTransfer_t) + 1024] __attribute__((aligned(64)));
	hddAtaTransfer_t *args = (hddAtaTransfer_t *)buf;
	args->lba = g->lba;
	args->size = 2;
	static u8 sect[1024] __attribute__((aligned(64)));
	if (fileXioDevctl("hdd0:", HDIOC_READSECTOR, args, sizeof(hddAtaTransfer_t), sect, 1024) != 0) return -1;
	HDLHeader *h = (HDLHeader *)sect;
	if (h->checksum != 0xdeadfeed) return -1;
	memset(h->gamename, 0, sizeof(h->gamename));
	strncpy(h->gamename, title, sizeof(h->gamename) - 1);
	args->lba = g->lba;
	args->size = 2;
	memcpy(args->data, sect, 1024);
	if (fileXioDevctl("hdd0:", HDIOC_WRITESECTOR, args, sizeof(hddAtaTransfer_t) + 1024, NULL, 0) != 0) return -1;
	snprintf(g->title, sizeof(g->title), "%s", title);
	make_sort_key(g);
	qsort(games, count, sizeof(Game), cmp);
	return 0;
}

int games_delete(int i) {
	Game *g = games_get(i);
	if (!g) return -1;
	char path[220];
	if (g->dev == DEV_HDD) snprintf(path, sizeof(path), "hdd0:%s", g->partition);
	else snprintf(path, sizeof(path), "%s", g->path);
	if (fileXioRemove(path) < 0) return -1;
	memmove(&games[i], &games[i + 1], (count - i - 1) * sizeof(Game));
	count--;
	return 0;
}
