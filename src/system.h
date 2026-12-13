#ifndef TSTATION_SYSTEM_H
#define TSTATION_SYSTEM_H

#include <stdbool.h>

/* Where things are. "pfs0:" is the OPL partition (covers, OPL's settings);
 * "pfs1:" is TStation's own partition when it isn't the same one. */
extern char opl_part[64];      /* e.g. "+OPL" (no "hdd0:") */
extern char opl_root[64];      /* e.g. "pfs0:/" or "pfs0:/OPL/" for __common */
extern char home_dir[256];     /* folder TStation was started from, readable path */
extern char home_part[64];     /* its partition, "" if not on the hard drive */
extern char home_pfs_path[256];/* path inside home_part, e.g. "/TStation/" */

/* Resets the IOP, loads TStation's drivers and mounts the drives. */
bool system_init(const char *argv0, char *err, int errlen);
bool file_exists(const char *path);
bool system_load_usb(void);

#endif
