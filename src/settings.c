/* Settings screens. Game and default settings are written to OPL's own files
 * (CFG/<game ID>.cfg, conf_game.cfg, conf_opl.cfg) in OPL's format, so OPL
 * uses them when TStation starts a game. */
#include "settings.h"

#include "games.h"
#include "menu.h"
#include "oplcfg.h"
#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

/* menu_enum returns nothing; this lets show_if be set on the new row inline */
#define menu_enum(M_, L_, V_, N_, H_) (menu_enum((M_), (L_), (V_), (N_), (H_)), &(M_)->items[(M_)->n - 1])

SettingsHooks settings_hooks;
int ts_video_480p = 0;
int ts_dev_usb = 0, ts_dev_mmce = 1;   /* USB is off by default: it adds a few seconds at start-up */

static Menu stack[3];
static int depth = 0;

static Menu *push(const char *title, void (*on_close)(void)) {
	if (depth >= 3) depth = 2;
	Menu *m = &stack[depth++];
	menu_reset(m, title, on_close);
	return m;
}

bool settings_active(void) { return depth > 0 || keyboard_active() || confirm_active(); }

static void sync_sources(void);
static void close_game(void);

void settings_update(const PadInput *in) {
	if (depth > 0 && stack[0].on_close == close_game) sync_sources();
	if (confirm_active()) { confirm_update(in); return; }
	if (keyboard_active()) { keyboard_update(in); return; }
	if (depth > 0 && !menu_update(&stack[depth - 1], in)) depth--;
}

void settings_draw(void) {
	if (depth > 0) menu_draw(&stack[depth - 1]);
	if (keyboard_active()) keyboard_draw();
	if (confirm_active()) confirm_draw();
}

static void mkdir_p(const char *dir) { fileXioMkdir(dir, 0777); }

/* ---- shared value lists ------------------------------------------------------ */
static const char *SOURCE_NAMES[] = { "Default settings", "This game only", NULL };
static const char *LOADER_NAMES[] = { "OPL", "Neutrino", NULL };
static const char *DMA_NAMES[] = { "MDMA 0", "MDMA 1", "MDMA 2", "UDMA 0", "UDMA 1", "UDMA 2", "UDMA 3", "UDMA 4", NULL };
static const char *GSM_NAMES[] = {
	"NTSC", "NTSC Non Interlaced", "PAL", "PAL Non Interlaced", "PAL @60Hz", "PAL @60Hz Non Interlaced",
	"PS1 NTSC (HDTV 480p @60Hz)", "PS1 PAL (HDTV 576p @50Hz)", "HDTV 480p @60Hz", "HDTV 576p @50Hz",
	"HDTV 720p @60Hz", "HDTV 1080i @60Hz", "HDTV 1080i @60Hz Non Interlaced", "VGA 640x480p @60Hz",
	"VGA 640x480p @72Hz", "VGA 640x480p @75Hz", "VGA 640x480p @85Hz", "VGA 640x960i @60Hz",
	"VGA 800x600p @56Hz", "VGA 800x600p @60Hz", "VGA 800x600p @72Hz", "VGA 800x600p @75Hz",
	"VGA 800x600p @85Hz", "VGA 1024x768p @60Hz", "VGA 1024x768p @70Hz", NULL };
static const char *CHEAT_MODES[] = { "Auto (all cheats)", "Choose in OPL", NULL };
static const char *PAD_MODES[] = { "DualShock 3/4 over USB", "DualShock 3/4 over Bluetooth", NULL };

/* ---- GSM / cheats / PADEMU values, used for one game or the defaults ---------- */
typedef struct {
	int gsm_en, gsm_mode, gsm_x, gsm_y, gsm_field;
	int cht_en, cht_mode;
	int pad_en, pad_bt, pad_p1, pad_v1, pad_p2, pad_v2;
	int pad_other;   /* PADEMU bits TStation doesn't show (multitap etc.), kept */
} Extras;

static void extras_read(Cfg *c, Extras *e) {
	e->gsm_en = cfg_get_int(c, "$EnableGSM", 0);
	e->gsm_mode = cfg_get_int(c, "$GSMVMode", 0);
	e->gsm_x = cfg_get_int(c, "$GSMXOffset", 0);
	e->gsm_y = cfg_get_int(c, "$GSMYOffset", 0);
	e->gsm_field = cfg_get_int(c, "$GSMFIELDFix", 0);
	e->cht_en = cfg_get_int(c, "$EnableCheat", 0);
	e->cht_mode = cfg_get_int(c, "$CheatMode", 0);
	e->pad_en = cfg_get_int(c, "$EnablePadEmu", 0);
	int s = cfg_get_int(c, "$PadEmuSettings", 0);
	e->pad_bt = s & 1;
	e->pad_p1 = (s >> 8) & 1;
	e->pad_p2 = (s >> 9) & 1;
	e->pad_v1 = (s >> 16) & 1;
	e->pad_v2 = (s >> 17) & 1;
	e->pad_other = s & ~((1 << 0) | (3 << 8) | (3 << 16));
	if (e->gsm_mode < 0 || e->gsm_mode > 24) e->gsm_mode = 0;
	if (e->cht_mode < 0 || e->cht_mode > 1) e->cht_mode = 0;
}

static int pad_bits(const Extras *e) {
	return e->pad_other | (e->pad_bt ? 1 : 0) | (e->pad_p1 << 8) | (e->pad_p2 << 9) | (e->pad_v1 << 16) | (e->pad_v2 << 17);
}

/* per game: zero values are left out, like OPL does */
static void set_or_remove(Cfg *c, const char *key, int v) {
	if (v) cfg_set_int(c, key, v);
	else cfg_remove(c, key);
}

static void extras_write_gsm(Cfg *c, const Extras *e, bool sparse) {
	if (sparse) {
		set_or_remove(c, "$EnableGSM", e->gsm_en); set_or_remove(c, "$GSMVMode", e->gsm_mode);
		set_or_remove(c, "$GSMXOffset", e->gsm_x); set_or_remove(c, "$GSMYOffset", e->gsm_y);
		set_or_remove(c, "$GSMFIELDFix", e->gsm_field);
	} else {
		cfg_set_int(c, "$EnableGSM", e->gsm_en); cfg_set_int(c, "$GSMVMode", e->gsm_mode);
		cfg_set_int(c, "$GSMXOffset", e->gsm_x); cfg_set_int(c, "$GSMYOffset", e->gsm_y);
		cfg_set_int(c, "$GSMFIELDFix", e->gsm_field);
	}
}

static void extras_write_cht(Cfg *c, const Extras *e, bool sparse) {
	if (sparse) { set_or_remove(c, "$EnableCheat", e->cht_en); set_or_remove(c, "$CheatMode", e->cht_mode); }
	else { cfg_set_int(c, "$EnableCheat", e->cht_en); cfg_set_int(c, "$CheatMode", e->cht_mode); }
}

static void extras_write_pad(Cfg *c, const Extras *e, bool sparse) {
	if (sparse) { set_or_remove(c, "$EnablePadEmu", e->pad_en); set_or_remove(c, "$PadEmuSettings", pad_bits(e)); }
	else { cfg_set_int(c, "$EnablePadEmu", e->pad_en); cfg_set_int(c, "$PadEmuSettings", pad_bits(e)); }
}

static void add_gsm(Menu *m, Extras *e) {
	menu_toggle(m, "Graphics Synthesizer Mode (GSM)", &e->gsm_en, "Forces a video mode, e.g. 480p, for games that don't offer it.");
	menu_enum(m, "  Video mode", &e->gsm_mode, GSM_NAMES, NULL)->show_if = &e->gsm_en;
	menu_int(m, "  Horizontal offset", &e->gsm_x, -100, 100, 1, NULL);
	m->items[m->n - 1].show_if = &e->gsm_en;
	menu_int(m, "  Vertical offset", &e->gsm_y, -100, 100, 1, NULL);
	m->items[m->n - 1].show_if = &e->gsm_en;
	menu_toggle(m, "  FIELD flipping fix", &e->gsm_field, "Fixes flickering or shaking in some games when GSM is on.");
	m->items[m->n - 1].show_if = &e->gsm_en;
}

static void add_cheats(Menu *m, Extras *e) {
	menu_toggle(m, "Cheats (PS2RD)", &e->cht_en, "Uses the game's cheat file in OPL's CHT folder.");
	menu_enum(m, "  Cheat mode", &e->cht_mode, CHEAT_MODES, NULL)->show_if = &e->cht_en;
}

static void add_pad(Menu *m, Extras *e) {
	menu_toggle(m, "Pad emulation (PADEMU)", &e->pad_en, "Lets a DualShock 3 or 4 work as a PS2 controller. Bluetooth pairing is done in OPL.");
	menu_enum(m, "  Connection", &e->pad_bt, PAD_MODES, NULL)->show_if = &e->pad_en;
	menu_toggle(m, "  Emulate port 1", &e->pad_p1, NULL); m->items[m->n - 1].show_if = &e->pad_en;
	menu_toggle(m, "  Port 1 vibration", &e->pad_v1, NULL); m->items[m->n - 1].show_if = &e->pad_en;
	menu_toggle(m, "  Emulate port 2", &e->pad_p2, NULL); m->items[m->n - 1].show_if = &e->pad_en;
	menu_toggle(m, "  Port 2 vibration", &e->pad_v2, NULL); m->items[m->n - 1].show_if = &e->pad_en;
}


/* ---- one game ------------------------------------------------------------------ */
static int g_index = -1;
static Cfg g_cfg, g_global;
static char g_cfg_path[200], g_global_path[200];
static int g_compat[6], g_dma, g_vmc1, g_vmc2, g_parental, g_loader;
static int g_gsm_src, g_cht_src, g_pad_src;
static Extras g_ex;
static char g_alt[64];
static char vmc_names_buf[32][40];
static const char *vmc_names[34];
static int vmc_count = 0;
static const char *vmc_root = "";

static void scan_vmcs(void) {
	vmc_count = 0;
	vmc_names[vmc_count++] = "Off";
	char dir[200];
	snprintf(dir, sizeof(dir), "%sVMC", vmc_root);
	int d = fileXioDopen(dir);
	if (d >= 0) {
		iox_dirent_t de;
		while (fileXioDread(d, &de) > 0 && vmc_count < 33) {
			int l = strlen(de.name);
			if (l < 5 || strcasecmp(de.name + l - 4, ".bin")) continue;
			snprintf(vmc_names_buf[vmc_count - 1], 40, "%.*s", l - 4, de.name);
			vmc_names[vmc_count] = vmc_names_buf[vmc_count - 1];
			vmc_count++;
		}
		fileXioDclose(d);
	}
	vmc_names[vmc_count] = NULL;
}

static int vmc_find(const char *name) {
	if (!name || !*name) return 0;
	for (int i = 1; i < vmc_count; i++) if (!strcmp(vmc_names[i], name)) return i;
	return 0;
}

static void save_game(void) {
	Game *g = games_get(g_index);
	if (!g) return;
	int compat = 0;
	for (int i = 0; i < 6; i++) compat |= (g_compat[i] ? 1 : 0) << i;
	set_or_remove(&g_cfg, "$Compatibility", compat);
	if (g_dma != 7) cfg_set_int(&g_cfg, "$DMA", g_dma); else cfg_remove(&g_cfg, "$DMA");
	if (g_vmc1) cfg_set(&g_cfg, "$VMC_0", vmc_names[g_vmc1]); else cfg_remove(&g_cfg, "$VMC_0");
	if (g_vmc2) cfg_set(&g_cfg, "$VMC_1", vmc_names[g_vmc2]); else cfg_remove(&g_cfg, "$VMC_1");
	set_or_remove(&g_cfg, "$ParentalLock", g_parental ? 1 : 0);
	/* TStation's own key; OPL ignores it */
	if (g_loader) cfg_set(&g_cfg, "$TStationLoader", "neutrino"); else cfg_remove(&g_cfg, "$TStationLoader");
	if (*g_alt) cfg_set(&g_cfg, "$AltStartup", g_alt); else cfg_remove(&g_cfg, "$AltStartup");

	/* GSM, cheats and PADEMU: this game's own values, or the shared defaults */
	if (g_gsm_src) { cfg_set_int(&g_cfg, "$GSMSource", 1); extras_write_gsm(&g_cfg, &g_ex, true); }
	else {
		cfg_remove(&g_cfg, "$GSMSource");
		Extras none = {0};
		extras_write_gsm(&g_cfg, &none, true);
		extras_write_gsm(&g_global, &g_ex, false);
	}
	if (g_cht_src) { cfg_set_int(&g_cfg, "$CheatsSource", 1); extras_write_cht(&g_cfg, &g_ex, true); }
	else {
		cfg_remove(&g_cfg, "$CheatsSource");
		Extras none = {0};
		extras_write_cht(&g_cfg, &none, true);
		extras_write_cht(&g_global, &g_ex, false);
	}
	if (g_pad_src) { cfg_set_int(&g_cfg, "$PADEMUSource", 1); extras_write_pad(&g_cfg, &g_ex, true); }
	else {
		cfg_remove(&g_cfg, "$PADEMUSource");
		Extras none = {0};
		none.pad_other = 0;
		extras_write_pad(&g_cfg, &none, true);
		extras_write_pad(&g_global, &g_ex, false);
	}

	if (g_cfg.dirty) {
		char dir[200];
		snprintf(dir, sizeof(dir), "%sCFG", games_root(g));
		mkdir_p(dir);
		if (!cfg_save(&g_cfg, g_cfg_path) && settings_hooks.show_message)
			settings_hooks.show_message("Couldn't save the game's settings.");
	}
	if (g_global.dirty) cfg_save(&g_global, g_global_path);
}

/* the source switches show the right values: game's own or the defaults */
static int last_gsm_src, last_cht_src, last_pad_src;
static void sync_sources(void) {
	if (g_gsm_src != last_gsm_src || g_cht_src != last_cht_src || g_pad_src != last_pad_src) {
		Extras from_game, from_glob;
		extras_read(&g_cfg, &from_game);
		extras_read(&g_global, &from_glob);
		if (g_gsm_src != last_gsm_src) {
			const Extras *s = g_gsm_src ? &from_game : &from_glob;
			g_ex.gsm_en = s->gsm_en; g_ex.gsm_mode = s->gsm_mode; g_ex.gsm_x = s->gsm_x; g_ex.gsm_y = s->gsm_y; g_ex.gsm_field = s->gsm_field;
		}
		if (g_cht_src != last_cht_src) {
			const Extras *s = g_cht_src ? &from_game : &from_glob;
			g_ex.cht_en = s->cht_en; g_ex.cht_mode = s->cht_mode;
		}
		if (g_pad_src != last_pad_src) {
			const Extras *s = g_pad_src ? &from_game : &from_glob;
			g_ex.pad_en = s->pad_en; g_ex.pad_bt = s->pad_bt; g_ex.pad_p1 = s->pad_p1; g_ex.pad_v1 = s->pad_v1;
			g_ex.pad_p2 = s->pad_p2; g_ex.pad_v2 = s->pad_v2; g_ex.pad_other = s->pad_other;
		}
		last_gsm_src = g_gsm_src; last_cht_src = g_cht_src; last_pad_src = g_pad_src;
	}
}

static void alt_done(const char *text) { snprintf(g_alt, sizeof(g_alt), "%s", text); }
static void act_alt(int arg) { (void)arg; keyboard_open("Alternative startup file (e.g. SLUS_123.45)", g_alt, 15, alt_done); }

static void rename_done(const char *text) {
	if (!*text) return;
	Game *g0 = games_get(g_index);
	char id[16];
	snprintf(id, sizeof(id), "%s", g0 ? g0->id : "");
	if (games_rename(g_index, text) != 0) {
		if (settings_hooks.show_message) settings_hooks.show_message("Couldn't rename the game.");
		return;
	}
	g_index = games_find_id(id);
	if (settings_hooks.games_changed) settings_hooks.games_changed(g_index);
	snprintf(stack[0].title, sizeof(stack[0].title), "%s", text);
}
static void act_rename(int arg) {
	(void)arg;
	Game *g = games_get(g_index);
	if (g) keyboard_open("Rename game", g->title, 60, rename_done);
}

static void delete_yes(void) {
	Game *g = games_get(g_index);
	if (!g) return;
	char id[16];
	snprintf(id, sizeof(id), "%s", g->id);
	if (games_delete(g_index) != 0) {
		if (settings_hooks.show_message) settings_hooks.show_message("Couldn't delete the game.");
		return;
	}
	if (*g_cfg_path) remove(g_cfg_path);
	depth = 0;
	if (settings_hooks.games_changed) settings_hooks.games_changed(g_index);
}
static void act_delete(int arg) {
	(void)arg;
	Game *g = games_get(g_index);
	if (!g) return;
	char q[240];
	snprintf(q, sizeof(q), "Delete \"%s\" from the hard drive? This can't be undone.", g->title);
	confirm_open(q, delete_yes);
}

static void reset_yes(void) {
	cfg_clear(&g_cfg);
	remove(g_cfg_path);
	depth = 0;
	settings_open_game(g_index);
}
static void act_reset(int arg) { (void)arg; confirm_open("Reset this game's settings to the defaults?", reset_yes); }

static void close_game(void) { save_game(); }

/* MemCard PRO 2 games start with Neutrino, so OPL's options don't apply */
static void open_neutrino_game(Game *g) {
	depth = 0;
	g_cfg_path[0] = 0;
	Menu *m = push(g->title, NULL);
	menu_header(m, "Starts with Neutrino");
	menu_action(m, "OPL's game settings don't apply to these games", NULL, 0,
	            "Neutrino has its own options; TStation starts it with fast boot.");
	menu_header(m, "Manage");
	menu_action(m, "Rename game", act_rename, 0, "Renames the ISO file.");
	menu_action(m, "Delete game", act_delete, 0, "Deletes the ISO file from the card.");
}

void settings_open_game(int idx) {
	Game *g = games_get(idx);
	if (!g) return;
	g_index = idx;
	if (g->dev == DEV_MMCE) { open_neutrino_game(g); return; }
	vmc_root = games_root(g);
	scan_vmcs();
	snprintf(g_cfg_path, sizeof(g_cfg_path), "%sCFG/%s.cfg", games_root(g), g->id);
	snprintf(g_global_path, sizeof(g_global_path), "%sconf_game.cfg", opl_config_dir());
	cfg_load(&g_cfg, g_cfg_path);
	cfg_load(&g_global, g_global_path);

	int compat = cfg_get_int(&g_cfg, "$Compatibility", 0);
	for (int i = 0; i < 6; i++) g_compat[i] = (compat >> i) & 1;
	g_dma = cfg_get_int(&g_cfg, "$DMA", 7);
	if (g_dma < 0 || g_dma > 7) g_dma = 7;
	g_vmc1 = vmc_find(cfg_get(&g_cfg, "$VMC_0"));
	g_vmc2 = vmc_find(cfg_get(&g_cfg, "$VMC_1"));
	g_parental = cfg_get_int(&g_cfg, "$ParentalLock", 0);
	const char *ld = cfg_get(&g_cfg, "$TStationLoader");
	g_loader = ld && !strcmp(ld, "neutrino");
	const char *alt = cfg_get(&g_cfg, "$AltStartup");
	snprintf(g_alt, sizeof(g_alt), "%s", alt ? alt : "");
	g_gsm_src = cfg_get_int(&g_cfg, "$GSMSource", 0) == 1;
	g_cht_src = cfg_get_int(&g_cfg, "$CheatsSource", 0) == 1;
	g_pad_src = cfg_get_int(&g_cfg, "$PADEMUSource", 0) == 1;
	last_gsm_src = !g_gsm_src; last_cht_src = !g_cht_src; last_pad_src = !g_pad_src;
	sync_sources();

	depth = 0;
	Menu *m = push(g->title, close_game);
	menu_header(m, "Loader");
	menu_enum(m, "Start with", &g_loader, LOADER_NAMES,
	          "Neutrino can run some games OPL can't. With Neutrino, OPL's settings below (GSM, cheats, PADEMU, modes) don't apply.");
	menu_header(m, "Compatibility");
	menu_toggle(m, "Mode 1: Accurate reads", &g_compat[0], "Reads the disc at the real drive's speed. Fixes some games that freeze.");
	menu_toggle(m, "Mode 2: Synchronous mode", &g_compat[1], "A different way of reading data. Try it if a game hangs while loading.");
	menu_toggle(m, "Mode 3: Unhook syscalls", &g_compat[2], "Removes OPL's hooks once the game runs. Needed by a few games.");
	menu_toggle(m, "Mode 4: Skip videos", &g_compat[3], "Skips FMV videos for games that crash on them.");
	menu_toggle(m, "Mode 5: Emulate DVD-DL", &g_compat[4], "For dual-layer games that were installed as one image.");
	menu_toggle(m, "Mode 6: Disable IGR", &g_compat[5], "Turns off in-game reset for this game.");
	menu_enum(m, "DMA mode", &g_dma, DMA_NAMES, "Hard drive transfer speed. Lower it if a game stutters or freezes.");
	MenuItem *it = menu_add(m, "Alternative startup", MI_TEXT);
	it->text = g_alt;
	it->act = act_alt;
	it->hint = "Boots a different file on the disc. Leave empty unless a game needs it.";

	menu_header(m, "Virtual memory cards");
	menu_enum(m, "Slot 1", &g_vmc1, vmc_names, "A .bin card in OPL's VMC folder. Create cards in OPL.");
	menu_enum(m, "Slot 2", &g_vmc2, vmc_names, NULL);

	menu_header(m, "Video (GSM)");
	menu_enum(m, "Use", &g_gsm_src, SOURCE_NAMES, "\"Default settings\" changes the defaults shared by all games.");
	add_gsm(m, &g_ex);

	menu_header(m, "Cheats");
	menu_enum(m, "Use", &g_cht_src, SOURCE_NAMES, NULL);
	add_cheats(m, &g_ex);

	menu_header(m, "Controllers (PADEMU)");
	menu_enum(m, "Use", &g_pad_src, SOURCE_NAMES, NULL);
	add_pad(m, &g_ex);

	menu_header(m, "Other");
	menu_toggle(m, "Parental lock", &g_parental, "Asks for OPL's parental lock password before the game starts.");

	menu_header(m, "Manage");
	menu_action(m, "Rename game", act_rename, 0, "Changes the name stored on the hard drive.");
	menu_action(m, "Reset settings", act_reset, 0, NULL);
	menu_action(m, "Delete game", act_delete, 0, "Removes the game's partition from the hard drive.");
}

/* ---- defaults and OPL options ---------------------------------------------------- */
static Cfg d_game, d_opl;
static char d_game_path[200], d_opl_path[200];
static Extras d_ex;
static int d_logo, d_spindown, d_480p, d_usb, d_mmce;

static void close_defaults(void) {
	extras_write_gsm(&d_game, &d_ex, false);
	extras_write_cht(&d_game, &d_ex, false);
	extras_write_pad(&d_game, &d_ex, false);
	if (d_game.dirty) cfg_save(&d_game, d_game_path);
	cfg_set_int(&d_opl, "ps2logo", d_logo);
	cfg_set_int(&d_opl, "hdd_spindown", d_spindown);
	if (d_opl.dirty) cfg_save(&d_opl, d_opl_path);
	if (d_480p != ts_video_480p || d_usb != ts_dev_usb || d_mmce != ts_dev_mmce) {
		ts_video_480p = d_480p;
		ts_dev_usb = d_usb;
		ts_dev_mmce = d_mmce;
		if (settings_hooks.tstation_changed) settings_hooks.tstation_changed();
	}
}

static void open_settings(int arg) {
	(void)arg;
	snprintf(d_game_path, sizeof(d_game_path), "%sconf_game.cfg", opl_config_dir());
	snprintf(d_opl_path, sizeof(d_opl_path), "%sconf_opl.cfg", opl_config_dir());
	cfg_load(&d_game, d_game_path);
	cfg_load(&d_opl, d_opl_path);
	extras_read(&d_game, &d_ex);
	d_logo = cfg_get_int(&d_opl, "ps2logo", 0) ? 1 : 0;
	d_spindown = cfg_get_int(&d_opl, "hdd_spindown", 0);
	d_480p = ts_video_480p;
	d_usb = ts_dev_usb;
	d_mmce = ts_dev_mmce;

	Menu *m = push("Settings", close_defaults);
	menu_header(m, "TStation");
	menu_toggle(m, "480p picture", &d_480p, "TStation's own picture. Takes effect the next time TStation starts.");
	menu_toggle(m, "USB games", &d_usb, "Lists ISOs in the USB drive's DVD and CD folders (started with OPL). Takes effect the next time TStation starts.");
	menu_toggle(m, "MemCard PRO 2 games", &d_mmce, "Lists ISOs on the card's SD (started with Neutrino). Takes effect the next time TStation starts.");
	menu_header(m, "Default game settings");
	add_gsm(m, &d_ex);
	add_cheats(m, &d_ex);
	add_pad(m, &d_ex);
	menu_header(m, "OPL");
	menu_toggle(m, "Show PS2 logo", &d_logo, "Shows the PlayStation 2 logo when a game starts.");
	menu_int(m, "Hard drive spin-down (minutes)", &d_spindown, 0, 20, 1, "Stops the drive after this many idle minutes in OPL. 0 = never.");
}

/* ---- apps ------------------------------------------------------------------------- */
typedef struct { char title[64]; char path[200]; } App;
static App apps[48];
static int app_count = 0;

static void add_app(const char *title, const char *path) {
	if (app_count >= 48 || !*title || !*path) return;
	snprintf(apps[app_count].title, sizeof(apps[0].title), "%s", title);
	snprintf(apps[app_count].path, sizeof(apps[0].path), "%s", path);
	app_count++;
}

/* OPL finds apps in conf_apps.cfg (title=path) and in APPS/<folder>/title.cfg */
static void scan_apps(void) {
	app_count = 0;
	char path[256];
	Cfg c;
	snprintf(path, sizeof(path), "%sconf_apps.cfg", opl_config_dir());
	if (cfg_load(&c, path))
		for (int i = 0; i < c.n; i++) add_app(c.lines[i].key, c.lines[i].value);
	snprintf(path, sizeof(path), "%sAPPS", opl_root);
	int d = fileXioDopen(path);
	if (d < 0) return;
	iox_dirent_t de;
	while (fileXioDread(d, &de) > 0) {
		if (de.name[0] == '.') continue;
		char tc[300];
		snprintf(tc, sizeof(tc), "%sAPPS/%s/title.cfg", opl_root, de.name);
		Cfg t;
		if (!cfg_load(&t, tc)) continue;
		const char *title = cfg_get(&t, "title"), *boot = cfg_get(&t, "boot");
		if (!title || !boot) continue;
		snprintf(tc, sizeof(tc), "%sAPPS/%s/%s", opl_root, de.name, boot);
		add_app(title, tc);
	}
	fileXioDclose(d);
}

static void act_launch_app(int i) {
	if (i < 0 || i >= app_count) return;
	if (settings_hooks.launch_elf) settings_hooks.launch_elf(apps[i].path, apps[i].title);
}

static void open_apps(int arg) {
	(void)arg;
	scan_apps();
	Menu *m = push("Apps", NULL);
	if (!app_count) {
		menu_header(m, "No apps found");
		menu_action(m, "OPL lists apps from conf_apps.cfg and the APPS folder", NULL, 0, NULL);
		return;
	}
	for (int i = 0; i < app_count; i++) menu_action(m, apps[i].title, act_launch_app, i, apps[i].path);
}

static void act_credits(int arg) {
	(void)arg;
	depth = 0;
	if (settings_hooks.show_credits) settings_hooks.show_credits();
}

static void act_exit(int arg) {
	(void)arg;
	depth = 0;
	if (settings_hooks.exit_app) settings_hooks.exit_app();
}

void settings_open_main(void) {
	depth = 0;
	Menu *m = push("TStation", NULL);
	menu_action(m, "Settings", open_settings, 0, "Default game settings, OPL options and TStation's picture.");
	menu_action(m, "Apps", open_apps, 0, "Programs from OPL's app list.");
	menu_action(m, "Credits", act_credits, 0, NULL);
	menu_action(m, "Exit to main menu", act_exit, 0, "Leaves TStation and goes back to the FreeMcBoot menu.");
}
