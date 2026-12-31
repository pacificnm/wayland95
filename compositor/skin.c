// Skins (skins/README.md): the window frames' part of one. A skin is a
// folder with a skin.ini, which the shell and the programs read too
// (apps/common/skin.cpp): the same files are taken and refused here, so a
// broken skin falls back to Windows 95 everywhere at once.
#define _GNU_SOURCE
#include <ctype.h>
#include <fontconfig/fontconfig.h>
#include <limits.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wlr/util/log.h>

#include "server.h"

#ifndef WAYLAND95_SKINS_DIR
#define WAYLAND95_SKINS_DIR "/usr/share/wayland95/skins"
#endif

#define MAX_FONTS 8

void skin_defaults(struct skin *skin)
{
	*skin = (struct skin){
		.id = "windows95",
		.font = "Liberation Sans",
		.border = 3,
		.title = 22,
		.resize_margin = 4,
		.button_w = 16,
		.button_h = 14,
		.button_gap = 2,
		.button_right = 3,
	};
}

// the colours a skin with its own must have (the colour scheme's)
static const char *const scheme_keys[] = {
	"face", "window", "windowText", "menu", "menuText", "selection", "selectionText",
	"activeTitle", "activeTitle2", "activeTitleText", "inactiveTitle", "inactiveTitle2", "inactiveTitleText",
};
#define NSCHEME ((int)(sizeof scheme_keys / sizeof scheme_keys[0]))

// #rrggbb or #aarrggbb
static bool color(const char *v, float out[4])
{
	size_t n = strlen(v);
	if (v[0] != '#' || (n != 7 && n != 9))
		return false;
	for (const char *p = v + 1; *p; ++p)
		if (!isxdigit((unsigned char)*p))
			return false;
	unsigned long c = strtoul(v + 1, NULL, 16);
	out[0] = ((c >> 16) & 0xff) / 255.0f;
	out[1] = ((c >> 8) & 0xff) / 255.0f;
	out[2] = (c & 0xff) / 255.0f;
	out[3] = n == 9 ? ((c >> 24) & 0xff) / 255.0f : 1.0f;
	return true;
}

static bool number(const char *v, int *out)
{
	size_t n = strlen(v);
	if (n < 1 || n > 3 || strspn(v, "0123456789") != n)
		return false;
	*out = atoi(v);
	return *out <= 200;
}

static bool valid_id(const char *id)
{
	size_t n = strlen(id);
	return n > 0 && n < 64 && id[0] != '-' && strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-") == n;
}

static bool is_file(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

// the skin's folder; false if there's no such skin
static bool find(const char *id, char *folder, size_t size)
{
	char path[PATH_MAX], exe[PATH_MAX / 2] = "";
	const char *test = getenv("WAYLAND95_SKINS_DIR"); // (the tests' own)
	const char *dirs[3];
	char beside[PATH_MAX], installed[PATH_MAX];
	int n = 0;
	if (test && *test) {
		dirs[n++] = test;
	} else {
		// next to the program in a build tree, else where they're installed
		ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
		char *slash = len > 0 ? strrchr(exe, '/') : NULL;
		if (slash) {
			*slash = 0;
			snprintf(beside, sizeof beside, "%s/skins", exe);
			snprintf(installed, sizeof installed, "%s/../share/wayland95/skins", exe);
			dirs[n++] = beside;
			dirs[n++] = installed;
		}
		dirs[n++] = WAYLAND95_SKINS_DIR;
	}
	for (int i = 0; i < n; ++i) {
		if (snprintf(path, sizeof path, "%s/%s/skin.ini", dirs[i], id) >= (int)sizeof path || !is_file(path))
			continue;
		return snprintf(folder, size, "%s/%s", dirs[i], id) < (int)size;
	}
	return false;
}

// a font of the skin's, for pango to find by its name
static void add_font(const char *folder, const char *name)
{
	static char *loaded[64];
	char path[PATH_MAX];
	if (name[0] == '/' || strstr(name, "..") || snprintf(path, sizeof path, "%s/%s", folder, name) >= (int)sizeof path)
		return;
	int i = 0;
	for (; i < 64 && loaded[i]; ++i)
		if (strcmp(loaded[i], path) == 0)
			return;
	if (i == 64 || !is_file(path) || !FcConfigAppFontAddFile(NULL, (const FcChar8 *)path)) {
		wlr_log(WLR_ERROR, "can't use the skin's font %s", path);
		return;
	}
	loaded[i] = strdup(path);
	pango_cairo_font_map_set_default(NULL); // (looks at the fonts anew)
}

static char *trim(char *s)
{
	while (isspace((unsigned char)*s))
		++s;
	size_t n = strlen(s);
	while (n && isspace((unsigned char)s[n - 1]))
		s[--n] = 0;
	return s;
}

static bool parse(FILE *f, struct skin *s, char fonts[MAX_FONTS][256], char *why, size_t why_size)
{
	char line[1024], group[64] = "";
	bool format = false, name = false, style = false, have[NSCHEME] = {0};
	bool frame_active = false, frame_inactive = false, accent = false;
	int edges = 0; // of a square skin's four bevel colours
	bool edge = false, inner = false, closing = false, maximize = false, minimize = false;
	while (fgets(line, sizeof line, f)) {
		char *l = trim(line);
		if (!*l || *l == ';')
			continue;
		if (*l == '[') {
			snprintf(group, sizeof group, "%.*s", (int)strcspn(l + 1, "]"), l + 1);
			continue;
		}
		char *eq = strchr(l, '=');
		if (!eq || eq == l)
			continue;
		*eq = 0;
		const char *key = trim(l), *value = trim(eq + 1);
		if (strcmp(group, "Skin") == 0) {
			if (strcmp(key, "Format") == 0) format = strcmp(value, "1") == 0;
			else if (strcmp(key, "Name") == 0) name = *value;
			else if (strcmp(key, "Style") == 0) {
				s->flat = strcmp(value, "flat") == 0;
				s->square = strcmp(value, "square") == 0;
				style = s->flat || s->square || strcmp(value, "bevel") == 0;
			}
		} else if (strcmp(group, "Colors") == 0) {
			float c[4];
			if (!color(value, c)) {
				snprintf(why, why_size, "Colors/%s isn't a color: %s", key, value);
				return false;
			}
			s->own_colors = true;
			for (int i = 0; i < NSCHEME; ++i)
				if (strcmp(key, scheme_keys[i]) == 0)
					have[i] = true;
			float *to = NULL;
			if (strcmp(key, "face") == 0) to = s->face;
			else if (strcmp(key, "windowText") == 0) to = s->text;
			else if (strcmp(key, "activeTitle") == 0) to = s->active_title;
			else if (strcmp(key, "activeTitle2") == 0) to = s->active_title2;
			else if (strcmp(key, "activeTitleText") == 0) to = s->active_title_text;
			else if (strcmp(key, "inactiveTitle") == 0) to = s->inactive_title;
			else if (strcmp(key, "inactiveTitle2") == 0) to = s->inactive_title2;
			else if (strcmp(key, "inactiveTitleText") == 0) to = s->inactive_title_text;
			else if (strcmp(key, "frameActive") == 0) to = s->frame_active, frame_active = true;
			else if (strcmp(key, "frameInactive") == 0) to = s->frame_inactive, frame_inactive = true;
			else if (strcmp(key, "light") == 0) to = s->light, edges |= 1;
			else if (strcmp(key, "highlight") == 0) to = s->highlight, edges |= 2;
			else if (strcmp(key, "edgeShadow") == 0) to = s->shadow, edges |= 4;
			else if (strcmp(key, "dark") == 0) to = s->dark, edges |= 8;
			else if (strcmp(key, "accent") == 0) to = s->accent, accent = true;
			else if (strcmp(key, "frameEdge") == 0) to = s->frame_edge, edge = true;
			else if (strcmp(key, "frameInner") == 0) to = s->frame_inner, inner = true;
			else if (strcmp(key, "captionClose") == 0) to = s->caption_close, closing = true;
			else if (strcmp(key, "captionMaximize") == 0) to = s->caption_maximize, maximize = true;
			else if (strcmp(key, "captionMinimize") == 0) to = s->caption_minimize, minimize = true;
			else if (strcmp(key, "captionMenu") == 0) to = s->caption_menu, s->menu_button = true;
			if (to)
				memcpy(to, c, sizeof c);
		} else if (strcmp(group, "Frame") == 0) {
			if (strcmp(key, "Title") == 0) s->title_centered = strcmp(value, "center") == 0;
		} else if (strcmp(group, "Metrics") == 0) {
			int n;
			if (!number(value, &n)) {
				snprintf(why, why_size, "Metrics/%s isn't a number from 0 to 200: %s", key, value);
				return false;
			}
			if (strcmp(key, "frameBorder") == 0) s->border = n;
			else if (strcmp(key, "frameBottom") == 0) s->bottom = n;
			else if (strcmp(key, "frameTitle") == 0) s->title = n;
			else if (strcmp(key, "frameRadius") == 0) s->radius = n;
			else if (strcmp(key, "frameResizeMargin") == 0) s->resize_margin = n;
			else if (strcmp(key, "captionWidth") == 0) s->button_w = n;
			else if (strcmp(key, "captionHeight") == 0) s->button_h = n;
			else if (strcmp(key, "captionRadius") == 0) s->button_radius = n;
			else if (strcmp(key, "captionGap") == 0) s->button_gap = n;
			else if (strcmp(key, "captionRight") == 0) s->button_right = n;
		} else if (strcmp(group, "Fonts") == 0) {
			if (strcmp(key, "Family") == 0 && *value)
				snprintf(s->font, sizeof s->font, "%s", value);
			else if (strcmp(key, "Sharp") == 0)
				s->sharp_text = strcmp(value, "true") == 0;
			else if (strncmp(key, "File", 4) == 0 && key[4] >= '1' && key[4] <= '0' + MAX_FONTS && !key[5])
				snprintf(fonts[key[4] - '1'], 256, "%s", value);
		}
	}
	if (!format || !name || !style) {
		snprintf(why, why_size, "%s", !format ? "its Format isn't 1" : !name ? "it has no Name"
				: "its Style isn't flat, bevel or square");
		return false;
	}
	for (int i = 0; i < NSCHEME && (s->flat || s->square || s->own_colors); ++i)
		if (!have[i]) {
			snprintf(why, why_size, "Colors/%s is missing", scheme_keys[i]);
			return false;
		}
	// (all of a set, or it isn't used)
	s->solid = s->flat && edge && inner;
	s->colored_buttons = s->flat && closing && maximize && minimize;
	s->menu_button = s->flat && s->menu_button;
	if (s->square && edges != 15) {
		snprintf(why, why_size, "Colors/%s is missing", !(edges & 1) ? "light" : !(edges & 2) ? "highlight"
				: !(edges & 4) ? "edgeShadow" : "dark");
		return false;
	}
	if (!accent)
		memcpy(s->accent, s->active_title_text, sizeof s->accent);
	if (!frame_active)
		memcpy(s->frame_active, s->accent, sizeof s->accent);
	if (!frame_inactive)
		memcpy(s->frame_inactive, s->inactive_title_text, sizeof s->accent);
	return true;
}

static int at_least(int v, int lo)
{
	return v < lo ? lo : v;
}

bool skin_load(const char *id, struct skin *skin)
{
	skin_defaults(skin);
	if (!*id || strcmp(id, skin->id) == 0)
		return true;
	char folder[PATH_MAX - 32], path[PATH_MAX], why[256] = "there's no such skin";
	char fonts[MAX_FONTS][256] = {0};
	FILE *f = NULL;
	if (valid_id(id) && find(id, folder, sizeof folder)) {
		snprintf(path, sizeof path, "%s/skin.ini", folder);
		f = fopen(path, "r");
	}
	bool ok = f && parse(f, skin, fonts, why, sizeof why);
	if (f)
		fclose(f);
	if (!ok) {
		wlr_log(WLR_ERROR, "skin \"%s\": %s; using Windows 95", id, why);
		skin_defaults(skin);
		return false;
	}
	snprintf(skin->id, sizeof skin->id, "%s", id);
	// a frame that still works, whatever the numbers: the buttons fit in the
	// title bar, the corners in it too, and there's an edge to take hold of
	skin->border = at_least(skin->border, skin->solid ? 4 : skin->flat || skin->square ? 1 : 3);
	// (its bar has two edges and something between them)
	skin->bottom = skin->square ? at_least(skin->bottom, 6) : 0;
	skin->button_w = at_least(skin->button_w, 12);
	skin->button_h = at_least(skin->button_h, 12);
	skin->title = at_least(skin->title, skin->button_h + 2);
	skin->resize_margin = at_least(skin->resize_margin, 4);
	if (skin->radius > skin->title)
		skin->radius = skin->title;
	if (!skin->flat)
		skin->radius = 0;
	for (int i = 0; i < MAX_FONTS; ++i)
		if (fonts[i][0])
			add_font(folder, fonts[i]);
	return true;
}
