#include "system.h"

#include <iopcontrol.h>
#include <iopheap.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

/* IOP drivers, built into the ELF (see Makefile) */
#define IRX(name) extern unsigned char name##_irx[]; extern unsigned int size_##name##_irx;
IRX(iomanX) IRX(fileXio) IRX(sio2man) IRX(mcman) IRX(mcserv) IRX(padman) IRX(mmceman)
IRX(ps2dev9) IRX(bdm) IRX(ata_bd) IRX(ps2hdd) IRX(ps2fs)
IRX(usbd_mini) IRX(usbmass_bd_mini) IRX(bdmfs_fatfs)

char opl_part[64] = "+OPL";
char opl_root[64] = "pfs0:/";
char home_dir[256] = "";
char home_part[64] = "";
char home_pfs_path[256] = "";

/* up to 4 open files, 20 buffers / 10 open files, 40 buffers (as NHDDL uses) */
static const char hdd_args[] = "-o\0" "4\0" "-n\0" "20";
static const char pfs_args[] = "-o\0" "10\0" "-n\0" "40";

static int load(const char *name, void *irx, unsigned size, int arglen, const char *args, char *err, int errlen) {
	int ret = 0, iopret = 0;
	ret = SifExecModuleBuffer(irx, size, arglen, args, &iopret);
	if (ret < 0 || iopret == 1) {
		snprintf(err, errlen, "Couldn't start %s (%d, %d)", name, ret, iopret);
		return -1;
	}
	return 0;
}

bool file_exists(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fclose(f);
	return true;
}

/* hdd0:__common/OPL/conf_hdd.cfg names the partition OPL keeps its files on */
static void read_opl_partition(void) {
	if (fileXioMount("pfs0:", "hdd0:__common", FIO_MT_RDONLY) < 0) return;
	FILE *f = fopen("pfs0:/OPL/conf_hdd.cfg", "rb");
	if (f) {
		char line[128];
		while (fgets(line, sizeof(line), f)) {
			if (strncmp(line, "hdd_partition=", 14)) continue;
			char *v = line + 14;
			v[strcspn(v, "\r\n")] = 0;
			if (*v) snprintf(opl_part, sizeof(opl_part), "%s", v);
		}
		fclose(f);
	}
	fileXioUmount("pfs0:");
}

/* argv[0] when started from the hard drive: "hdd0:PART:pfs:/dir/TSTATION.ELF"
 * (FreeMcBoot) or "hdd0:/PART/dir/TSTATION.ELF" (some launchers). */
static void parse_home(const char *argv0) {
	char tmp[256];
	snprintf(tmp, sizeof(tmp), "%s", argv0 ? argv0 : "");
	char *slash = strrchr(tmp, '/');
	if (!strncmp(tmp, "hdd0:", 5)) {
		char *rest = tmp + 5, *path = NULL;
		char *p = strstr(rest, ":pfs:");
		if (p) { *p = 0; path = p + 5; snprintf(home_part, sizeof(home_part), "%s", rest); }
		else if (*rest == '/') {
			rest++;
			char *s = strchr(rest, '/');
			if (s) { *s = 0; path = s + 1; snprintf(home_part, sizeof(home_part), "%s", rest); }
		}
		if (path) {
			char dir[256];
			snprintf(dir, sizeof(dir), "/%s", *path == '/' ? path + 1 : path);
			char *ls = strrchr(dir, '/');
			if (ls) ls[1] = 0;
			snprintf(home_pfs_path, sizeof(home_pfs_path), "%s", dir);
		}
		return;
	}
	if (slash) { slash[1] = 0; snprintf(home_dir, sizeof(home_dir), "%s", tmp); }
}

/* USB drives: only loaded when USB games are switched on */
bool system_load_usb(void) {
	char err[64];
	if (load("bdmfs_fatfs", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, err, sizeof(err))) return false;
	if (load("usbd", usbd_mini_irx, size_usbd_mini_irx, 0, NULL, err, sizeof(err))) return false;
	if (load("usbmass", usbmass_bd_mini_irx, size_usbmass_bd_mini_irx, 0, NULL, err, sizeof(err))) return false;
	/* give the drive a moment to show up */
	for (int i = 0; i < 30; i++) {
		int d = fileXioDopen("mass0:/");
		if (d >= 0) { fileXioDclose(d); return true; }
		usleep(100 * 1000);
	}
	return false;
}

bool system_init(const char *argv0, char *err, int errlen) {
	parse_home(argv0);

	SifInitRpc(0);
	while (!SifIopReset("", 0)) {}
	while (!SifIopSync()) {}
	SifInitRpc(0);
	SifLoadFileInit();
	SifInitIopHeap();
	sbv_patch_enable_lmb();
	sbv_patch_disable_prefix_check();
	sbv_patch_fileio();

	if (load("iomanX", iomanX_irx, size_iomanX_irx, 0, NULL, err, errlen)) return false;
	if (load("fileXio", fileXio_irx, size_fileXio_irx, 0, NULL, err, errlen)) return false;
	fileXioInit();
	if (load("sio2man", sio2man_irx, size_sio2man_irx, 0, NULL, err, errlen)) return false;
	if (load("mcman", mcman_irx, size_mcman_irx, 0, NULL, err, errlen)) return false;
	if (load("mcserv", mcserv_irx, size_mcserv_irx, 0, NULL, err, errlen)) return false;
	if (load("padman", padman_irx, size_padman_irx, 0, NULL, err, errlen)) return false;
	/* MemCard PRO 2 / SD2PSX driver: optional, used to send game IDs */
	char ignore[64];
	load("mmceman", mmceman_irx, size_mmceman_irx, 0, NULL, ignore, sizeof(ignore));
	if (load("ps2dev9", ps2dev9_irx, size_ps2dev9_irx, 0, NULL, err, errlen)) return false;
	if (load("bdm", bdm_irx, size_bdm_irx, 0, NULL, err, errlen)) return false;
	if (load("ata_bd", ata_bd_irx, size_ata_bd_irx, 0, NULL, err, errlen)) return false;
	sleep(1);   /* the HDD driver can hang if started too soon after ata_bd */
	if (load("ps2hdd", ps2hdd_irx, size_ps2hdd_irx, sizeof(hdd_args), hdd_args, err, errlen)) return false;
	if (load("ps2fs", ps2fs_irx, size_ps2fs_irx, sizeof(pfs_args), pfs_args, err, errlen)) return false;

	/* wait for the drive */
	int tries;
	for (tries = 0; tries < 10; tries++) {
		int d = fileXioDopen("hdd0:");
		if (d >= 0) { fileXioDclose(d); break; }
		sleep(1);
	}
	if (tries == 10) { snprintf(err, errlen, "No internal hard drive found"); return false; }

	read_opl_partition();
	char part[80];
	snprintf(part, sizeof(part), "hdd0:%s", opl_part);
	if (fileXioMount("pfs0:", part, FIO_MT_RDWR) < 0) {
		snprintf(err, errlen, "Couldn't open the OPL partition %s", opl_part);
		return false;
	}
	if (!strcmp(opl_part, "__common")) snprintf(opl_root, sizeof(opl_root), "pfs0:/OPL/");

	/* TStation's own folder */
	if (*home_part) {
		if (!strcmp(home_part, opl_part)) {
			snprintf(home_dir, sizeof(home_dir), "pfs0:%s", home_pfs_path);
		} else {
			snprintf(part, sizeof(part), "hdd0:%s", home_part);
			if (fileXioMount("pfs1:", part, FIO_MT_RDONLY) >= 0)
				snprintf(home_dir, sizeof(home_dir), "pfs1:%s", home_pfs_path);
		}
	}
	return true;
}
