#include "launch.h"

#include "system.h"

#include <elf-loader.h>
#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

char opl_path[256] = "";   /* "pfs0:/..." or "pfs1:/..." */

/* Where OPL might be. A path set in tstation.cfg (opl=...) wins. */
bool launch_find_opl(const char *configured) {
	char c[300];
	if (configured && *configured) {
		if (strchr(configured, ':')) snprintf(c, sizeof(c), "%s", configured);
		else snprintf(c, sizeof(c), "%s%s", home_dir, configured);
		if (file_exists(c)) { snprintf(opl_path, sizeof(opl_path), "%s", c); return true; }
	}
	const char *names[] = { "OPNPS2LD.ELF", "OPL.ELF", "opl.elf" };
	for (int i = 0; i < 3; i++) {
		if (*home_dir) {
			snprintf(c, sizeof(c), "%s%s", home_dir, names[i]);
			if (file_exists(c)) { snprintf(opl_path, sizeof(opl_path), "%s", c); return true; }
		}
		snprintf(c, sizeof(c), "%s%s", opl_root, names[i]);
		if (file_exists(c)) { snprintf(opl_path, sizeof(opl_path), "%s", c); return true; }
		snprintf(c, sizeof(c), "pfs0:/APPS/%s", names[i]);
		if (file_exists(c)) { snprintf(opl_path, sizeof(opl_path), "%s", c); return true; }
	}
	return false;
}

/* MemCard PRO 2 / SD2PSX: switch to the game's own memory card.
 * Same calls as NHDDL (mmceman devctl 0x8 = set game ID, 0x2 = status). */
void launch_send_game_id(const char *id) {
	char mp[] = "mmce0:";
	for (int port = 0; port < 2; port++) {
		mp[4] = '0' + port;
		if (fileXioDevctl(mp, 0x1, NULL, 0, NULL, 0) < 0) continue;            /* is a card there? */
		if (fileXioDevctl(mp, 0x8, (void *)id, strlen(id) + 1, NULL, 0) < 0) continue;
		for (int i = 0; i < 50; i++) {                                         /* up to ~5 s */
			usleep(100 * 1000);
			if ((fileXioDevctl(mp, 0x2, NULL, 0, NULL, 0) & 1) == 0) break;
		}
	}
}

static int run(int argc, char *argv[]) {
	/* "pfs0:/dir/OPL.ELF" -> file "pfs:/dir/OPL.ELF" on partition "hdd0:+OPL:" */
	char file[300], part[80];
	if (!strncmp(opl_path, "pfs", 3) && opl_path[4] == ':') {
		const char *p = opl_path[3] == '0' ? opl_part : home_part;
		snprintf(file, sizeof(file), "pfs:%s", opl_path + 5);
		snprintf(part, sizeof(part), "hdd0:%s:", p);
		argv[0] = opl_path;
		return LoadELFFromFileWithPartition(file, part, argc, argv);
	}
	argv[0] = opl_path;
	return LoadELFFromFile(opl_path, argc, argv);
}

int launch_game(const char *id, unsigned lba) {
	launch_send_game_id(id);
	/* OPL's direct start: startup, start sector, OPL partition, "mini" */
	static char sid[32], slba[16], spart[64];
	snprintf(sid, sizeof(sid), "%s", id);
	snprintf(slba, sizeof(slba), "%u", lba);
	snprintf(spart, sizeof(spart), "%s", opl_part);
	char *argv[5] = { NULL, sid, slba, spart, "mini" };
	return run(5, argv);
}

int launch_opl_menu(void) {
	char *argv[1] = { NULL };
	return run(1, argv);
}
