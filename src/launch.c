#include "launch.h"

#include "system.h"

#include <elf-loader.h>
#include <kernel.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

char opl_path[256] = "";   /* "pfs0:/..." or "pfs1:/..." */
char neutrino_path[256] = "";

#ifdef EMBED_OPL
extern unsigned char opl_elf[];
extern unsigned int size_opl_elf;

/* TStation carries its own OPL. It's written to the OPL partition once (and
 * again whenever TStation's copy changes) so the PS2's loader can start it. */
static bool install_builtin_opl(void) {
	char path[200];
	snprintf(path, sizeof(path), "%sTSTATION_OPL.ELF", opl_root);
	FILE *f = fopen(path, "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		long n = ftell(f);
		bool same = n == (long)size_opl_elf;
		if (same) {
			/* compare the end of the file too, where versions differ */
			static unsigned char tail[4096];
			long k = n < 4096 ? n : 4096;
			fseek(f, n - k, SEEK_SET);
			same = fread(tail, 1, k, f) == (size_t)k && !memcmp(tail, opl_elf + n - k, k);
		}
		fclose(f);
		if (same) { snprintf(opl_path, sizeof(opl_path), "%s", path); return true; }
	}
	f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(opl_elf, 1, size_opl_elf, f) == size_opl_elf;
	fclose(f);
	fileXioSync("pfs0:", FXIO_WAIT);
	if (ok) snprintf(opl_path, sizeof(opl_path), "%s", path);
	return ok;
}
#endif

/* Which OPL starts the games: a path set in tstation.cfg (opl=...) wins, then
 * TStation's built-in OPL, then an OPL found on the drive. */
bool launch_find_opl(const char *configured) {
	char c[300];
	if (configured && *configured) {
		if (strchr(configured, ':')) snprintf(c, sizeof(c), "%s", configured);
		else snprintf(c, sizeof(c), "%s%s", home_dir, configured);
		if (file_exists(c)) { snprintf(opl_path, sizeof(opl_path), "%s", c); return true; }
	}
#ifdef EMBED_OPL
	if (install_builtin_opl()) return true;
#endif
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

static int run_path(const char *path, int argc, char *argv[]) {
	/* make sure everything written to the hard drive is really on it */
	fileXioDevctl("pfs:", 0x5801 /* PDIOC_CLOSEALL */, NULL, 0, NULL, 0);
	fileXioSync("pfs0:", FXIO_WAIT);
	/* "pfs0:/dir/OPL.ELF" -> file "pfs:/dir/OPL.ELF" on partition "hdd0:+OPL:" */
	static char file[300], part[80], arg0[300];
	snprintf(arg0, sizeof(arg0), "%s", path);
	argv[0] = arg0;
	if (!strncmp(path, "pfs", 3) && (path[3] == '0' || path[3] == '1') && path[4] == ':') {
		const char *p = path[3] == '0' ? opl_part : home_part;
		snprintf(file, sizeof(file), "pfs:%s", path + 5);
		snprintf(part, sizeof(part), "hdd0:%s:", p);
		/* the loader adds the program's own path as argv[0] itself, so pass
		 * only the arguments after it */
		return LoadELFFromFileWithPartition(file, part, argc - 1, argv + 1);
	}
	return LoadELFFromFile(arg0, argc - 1, argv + 1);
}

static int run(int argc, char *argv[]) { return run_path(opl_path, argc, argv); }

int launch_elf(const char *path) {
	char *argv[1] = { NULL };
	return run_path(path, 1, argv);
}

/* Neutrino reads its own modules from its folder, so it has to be somewhere it
 * can reach after it restarts the PS2's I/O processor: the MemCard PRO 2's SD
 * card or a memory card is safest. */
bool launch_find_neutrino(const char *configured) {
	char c[300];
	if (configured && *configured && file_exists(configured)) { snprintf(neutrino_path, sizeof(neutrino_path), "%s", configured); return true; }
	const char *paths[] = {
		"mmce0:/neutrino/neutrino.elf", "mmce1:/neutrino/neutrino.elf",
		"mc0:/APPS/neutrino/neutrino.elf", "mc1:/APPS/neutrino/neutrino.elf",
		"mc0:/NEUTRINO/NEUTRINO.ELF", "mc1:/NEUTRINO/NEUTRINO.ELF",
		"mass0:/neutrino/neutrino.elf",
	};
	for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
		if (file_exists(paths[i])) { snprintf(neutrino_path, sizeof(neutrino_path), "%s", paths[i]); return true; }
	(void)c;
	return false;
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

int launch_usb_game(const char *id, const char *file, int cd) {
	launch_send_game_id(id);
	/* OPL's direct start for USB: file name, startup, media, "bdm" */
	static char sfile[160], sid[32];
	snprintf(sfile, sizeof(sfile), "%s", file);
	snprintf(sid, sizeof(sid), "%s", id);
	char *argv[5] = { NULL, sfile, sid, cd ? "CD" : "DVD", "bdm" };
	return run(5, argv);
}

int launch_neutrino_game(const char *id, const char *iso_path, const char *bsd) {
	if (!*neutrino_path) return -1;
	launch_send_game_id(id);
	static char a_bsd[32], a_dvd[240];
	snprintf(a_bsd, sizeof(a_bsd), "-bsd=%s", bsd);
	snprintf(a_dvd, sizeof(a_dvd), "-dvd=%s", iso_path);
	char *argv[4] = { NULL, a_bsd, a_dvd, "-qb" };
	return run_path(neutrino_path, 4, argv);
}

int launch_neutrino_hdl(const char *id, const char *partition) {
	if (!*neutrino_path) return -1;
	launch_send_game_id(id);
	/* as NHDDL starts HDLoader games: ATA device, HDL file system */
	static char a_dvd[80];
	snprintf(a_dvd, sizeof(a_dvd), "-dvd=hdl:%s", partition);
	char *argv[4] = { NULL, "-bsd=ata", "-bsdfs=hdl", a_dvd };
	return run_path(neutrino_path, 4, argv);
}

/* Back to the system menu: starting OSDSYS brings FreeMcBoot back up, the
 * same as switching on. A path set with exit= in tstation.cfg is used instead. */
void launch_exit(const char *exit_path) {
	fileXioDevctl("pfs:", 0x5801 /* PDIOC_CLOSEALL */, NULL, 0, NULL, 0);
	fileXioSync("pfs0:", FXIO_WAIT);
	if (exit_path && *exit_path && strcasecmp(exit_path, "rom0:OSDSYS")) {
		launch_elf(exit_path);
		return;   /* only if that failed */
	}
	fileXioUmount("pfs0:");
	fileXioUmount("pfs1:");
	LoadExecPS2("rom0:OSDSYS", 0, NULL);
}

int launch_opl_menu(void) {
	char *argv[1] = { NULL };
	return run(1, argv);
}
