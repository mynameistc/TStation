#ifndef TSTATION_OPLCFG_H
#define TSTATION_OPLCFG_H

#include <stdbool.h>

/* OPL's settings files: one "key=value" per line. Lines TStation doesn't
 * know about are kept as they are. */
#define CFG_MAX 160

typedef struct {
	char key[48];
	char value[200];
} CfgLine;

typedef struct {
	CfgLine lines[CFG_MAX];
	int n;
	bool dirty;
} Cfg;

void cfg_clear(Cfg *c);
bool cfg_load(Cfg *c, const char *path);
bool cfg_save(Cfg *c, const char *path);
const char *cfg_get(Cfg *c, const char *key);       /* NULL if missing */
int cfg_get_int(Cfg *c, const char *key, int def);
void cfg_set(Cfg *c, const char *key, const char *value);
void cfg_set_int(Cfg *c, const char *key, int v);
void cfg_remove(Cfg *c, const char *key);

/* Where OPL keeps its own settings: a memory card's OPL folder if it has
 * conf_opl.cfg there (as OPL checks first), otherwise the OPL partition. */
const char *opl_config_dir(void);

#endif
