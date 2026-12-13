#include "oplcfg.h"

#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cfg_clear(Cfg *c) { c->n = 0; c->dirty = false; }

bool cfg_load(Cfg *c, const char *path) {
	cfg_clear(c);
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	char line[300];
	while (fgets(line, sizeof(line), f) && c->n < CFG_MAX) {
		line[strcspn(line, "\r\n")] = 0;
		char *eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		snprintf(c->lines[c->n].key, sizeof(c->lines[0].key), "%s", line);
		snprintf(c->lines[c->n].value, sizeof(c->lines[0].value), "%s", eq + 1);
		c->n++;
	}
	fclose(f);
	return true;
}

bool cfg_save(Cfg *c, const char *path) {
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	for (int i = 0; i < c->n; i++) fprintf(f, "%s=%s\r\n", c->lines[i].key, c->lines[i].value);
	fclose(f);
	c->dirty = false;
	return true;
}

static int find(Cfg *c, const char *key) {
	for (int i = 0; i < c->n; i++)
		if (!strcmp(c->lines[i].key, key)) return i;
	return -1;
}

const char *cfg_get(Cfg *c, const char *key) {
	int i = find(c, key);
	return i < 0 ? NULL : c->lines[i].value;
}

int cfg_get_int(Cfg *c, const char *key, int def) {
	const char *v = cfg_get(c, key);
	return v && *v ? (int)strtol(v, NULL, 0) : def;
}

void cfg_set(Cfg *c, const char *key, const char *value) {
	int i = find(c, key);
	if (i < 0) {
		if (c->n >= CFG_MAX) return;
		i = c->n++;
		snprintf(c->lines[i].key, sizeof(c->lines[0].key), "%s", key);
	} else if (!strcmp(c->lines[i].value, value)) {
		return;
	}
	snprintf(c->lines[i].value, sizeof(c->lines[0].value), "%s", value);
	c->dirty = true;
}

void cfg_set_int(Cfg *c, const char *key, int v) {
	char b[16];
	snprintf(b, sizeof(b), "%d", v);
	cfg_set(c, key, b);
}

void cfg_remove(Cfg *c, const char *key) {
	int i = find(c, key);
	if (i < 0) return;
	memmove(&c->lines[i], &c->lines[i + 1], (c->n - i - 1) * sizeof(CfgLine));
	c->n--;
	c->dirty = true;
}

const char *opl_config_dir(void) {
	static char dir[64] = "";
	if (*dir) return dir;
	if (file_exists("mc0:/OPL/conf_opl.cfg")) snprintf(dir, sizeof(dir), "mc0:/OPL/");
	else if (file_exists("mc1:/OPL/conf_opl.cfg")) snprintf(dir, sizeof(dir), "mc1:/OPL/");
	else snprintf(dir, sizeof(dir), "%s", opl_root);
	return dir;
}
