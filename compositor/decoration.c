// The Win95 window frame, for programs that leave decorations to the
// desktop: a raised 3-pixel border, the title bar (gradient, bold title,
// minimize/maximize/close buttons) and an invisible grab zone just outside
// the border for resizing. Drawn with cairo and pango into four strips in
// the scene (the top with the title bar, the bottom, left and right edges:
// a picture the size of the window would be megabytes of nothing, redrawn
// at every step of a resize), and redrawn only when its size, title, state
// or the colour scheme changes. Sizes and shapes are the skin's (skin.c):
// what's described here is Windows 95's; a flat skin has a thin line, rounded
// top corners and line symbols instead (draw_flat).
//
// Layout, in frame coordinates (0,0 is the frame's outer corner; the
// window's content starts at the border's width, and that and the title's):
//
//   ┌───────────────────────────────────────────┐ bevel: highlight, light /
//   │ ▓▓▓ Title text...          [_][□]  [X] ▓▓ │ shadow, dark (as Bevel.qml)
//   ├───────────────────────────────────────────┤
//   │                 content                   │
//   └───────────────────────────────────────────┘
#include <cairo.h>
#include <drm_fourcc.h>
#include <pango/pangocairo.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/util/edges.h>
#include <wlr/util/log.h>

#include "server.h"

#define RESIZE_END 28  // a square skin's bottom bar: this much of it at each end is the corner
#define CORNER 16      // resizing along an edge this close to a corner takes both

// ------------------------------------------------- a cairo image as a buffer

struct frame_buffer {
	struct wlr_buffer base;
	cairo_surface_t *surface;
};

static void fb_destroy(struct wlr_buffer *wlr_buffer)
{
	struct frame_buffer *fb = wl_container_of(wlr_buffer, fb, base);
	cairo_surface_destroy(fb->surface);
	free(fb);
}

static bool fb_begin(struct wlr_buffer *wlr_buffer, uint32_t flags, void **data, uint32_t *format, size_t *stride)
{
	struct frame_buffer *fb = wl_container_of(wlr_buffer, fb, base);
	if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE)
		return false;
	*data = cairo_image_surface_get_data(fb->surface);
	*format = DRM_FORMAT_ARGB8888; // cairo's ARGB32: premultiplied, native endian, as wl_shm's
	*stride = cairo_image_surface_get_stride(fb->surface);
	return true;
}

static void fb_end(struct wlr_buffer *wlr_buffer)
{
}

static const struct wlr_buffer_impl fb_impl = {
	.destroy = fb_destroy,
	.begin_data_ptr_access = fb_begin,
	.end_data_ptr_access = fb_end,
};

// ------------------------------------------------------------------ layout

static const struct skin *skin_of(struct view *view)
{
	return &view->server->settings.skin;
}

static int frame_top(const struct skin *k)
{
	return k->border + k->title;
}

// (a square skin's is a bar to resize by)
static int frame_bottom(const struct skin *k)
{
	return k->bottom ? k->bottom : k->border;
}

static void frame_size(struct view *view, int *fw, int *fh)
{
	const struct skin *k = skin_of(view);
	*fw = view->frame_w + 2 * k->border;
	*fh = view->frame_h + frame_top(k) + frame_bottom(k);
}

// the top corners' radius now: square at the screen's edge
static int corner_radius(struct view *view)
{
	return view->maximized ? 0 : skin_of(view)->radius;
}

// where something HEIGHT high goes in the title bar. A solid frame's bar
// reaches up through its border, so the middle is that of all of it, except
// in a maximized window, whose border is off the screen.
static int title_middle(const struct skin *k, bool maximized, int height)
{
	if (k->square) // (its last line is the black one under the bar)
		return k->border + (k->title - 1 - height) / 2;
	return k->solid && !maximized ? (frame_top(k) - height) / 2 : k->border + (k->title - height) / 2;
}

// the button's box in frame coordinates
static struct wlr_box button_box(const struct skin *k, int fw, bool maximized, enum frame_part part)
{
	int x = fw - k->border - k->button_right - k->button_w; // close
	if (k->square && part != PART_CLOSE) // the other two at the left
		x = k->border + k->button_right + (part == PART_MAXIMIZE ? k->button_w + k->button_gap : 0);
	else if (part == PART_MENU)
		x = k->border + k->button_right;
	else if (part == PART_MAXIMIZE)
		x -= k->button_w + k->button_gap;
	else if (part == PART_MINIMIZE)
		x -= 2 * (k->button_w + k->button_gap);
	return (struct wlr_box){x, title_middle(k, maximized, k->button_h), k->button_w, k->button_h};
}

void view_frame_insets(struct view *view, int *left, int *top, int *right, int *bottom)
{
	bool on = view->ssd && !view->fullscreen;
	const struct skin *k = skin_of(view);
	*left = *right = on ? k->border : 0;
	*bottom = on ? frame_bottom(k) : 0;
	*top = on ? frame_top(k) : 0;
}

// ----------------------------------------------------------------- drawing

static void fill(cairo_t *cr, const float c[4], double x, double y, double w, double h)
{
	cairo_set_source_rgba(cr, c[0], c[1], c[2], c[3]);
	cairo_rectangle(cr, x, y, w, h);
	cairo_fill(cr);
}

// the two-pixel Win95 bevel, as Bevel.qml draws it
static void bevel(cairo_t *cr, const struct settings *s, int x, int y, int w, int h, bool raised)
{
	const float *tl0 = raised ? s->highlight : s->shadow, *tl1 = raised ? s->light : s->dark;
	const float *br1 = raised ? s->shadow : s->light, *br0 = raised ? s->dark : s->highlight;
	fill(cr, s->face, x + 2, y + 2, w - 4, h - 4);
	fill(cr, tl0, x, y, w, 1);
	fill(cr, tl0, x, y, 1, h);
	fill(cr, tl1, x + 1, y + 1, w - 2, 1);
	fill(cr, tl1, x + 1, y + 1, 1, h - 2);
	fill(cr, br1, x + 1, y + h - 2, w - 2, 1);
	fill(cr, br1, x + w - 2, y + 1, 1, h - 2);
	fill(cr, br0, x, y + h - 1, w, 1);
	fill(cr, br0, x + w - 1, y, 1, h);
}

static void draw_glyph(cairo_t *cr, const struct settings *s, enum frame_part part, bool maximized,
		int bx, int by)
{
	const float *ink = s->dark;
	// Win95 inverts dark faces' ink (high contrast schemes)
	float lum = (s->face[0] + s->face[1] + s->face[2]) / 3.0f;
	static const float white[4] = {1, 1, 1, 1};
	if (lum < 0.25f)
		ink = white;
	switch (part) {
	case PART_CLOSE: {
		// an 8x7 X, two pixels thick
		static const char *rows[] = {
			"XX....XX", ".XX..XX.", "..XXXX..", "...XX...", "..XXXX..", ".XX..XX.", "XX....XX",
		};
		for (int r = 0; r < 7; ++r)
			for (int c = 0; c < 8; ++c)
				if (rows[r][c] == 'X')
					fill(cr, ink, bx + 4 + c, by + 3 + r, 1, 1);
		break;
	}
	case PART_MAXIMIZE:
		if (!maximized) {
			// a window: 9x9 outline with a thick top
			int x = bx + 3, y = by + 2;
			fill(cr, ink, x, y, 9, 2);
			fill(cr, ink, x, y, 1, 9);
			fill(cr, ink, x + 8, y, 1, 9);
			fill(cr, ink, x, y + 8, 9, 1);
		} else {
			// restore: two overlapping windows
			int x = bx + 5, y = by + 2;
			fill(cr, ink, x, y, 6, 2);
			fill(cr, ink, x + 5, y, 1, 6);
			fill(cr, ink, x, y, 1, 3);
			fill(cr, ink, x + 3, y + 5, 3, 1);
			x = bx + 3;
			y = by + 5;
			fill(cr, ink, x, y, 6, 2);
			fill(cr, ink, x, y, 1, 6);
			fill(cr, ink, x + 5, y, 1, 6);
			fill(cr, ink, x, y + 5, 6, 1);
		}
		break;
	case PART_MINIMIZE:
		fill(cr, ink, bx + 4, by + 9, 6, 2);
		break;
	default:
		break;
	}
}

static void draw_button(cairo_t *cr, const struct settings *s, int fw, enum frame_part part,
		bool pressed, bool maximized)
{
	struct wlr_box b = button_box(&s->skin, fw, maximized, part);
	bevel(cr, s, b.x, b.y, b.width, b.height, !pressed);
	int off = pressed ? 1 : 0;
	// (its symbols are drawn for a 16x14 button: in the middle of another)
	draw_glyph(cr, s, part, maximized, b.x + (b.width - 16) / 2 + off, b.y + (b.height - 14) / 2 + off);
}

// the title, cut short with "..." before the buttons
// (CENTER > 0: in the middle of a frame that wide, where there's room for it)
static void draw_title(cairo_t *cr, const struct settings *s, bool active, bool maximized, const char *title,
		int x, int w, int center, PangoWeight weight)
{
	if (!title || !*title || w <= 8)
		return;
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_DEFAULT);
	PangoLayout *layout = pango_cairo_create_layout(cr);
	if (s->skin.sharp_text) {
		cairo_font_options_t *options = cairo_font_options_create();
		cairo_font_options_set_hint_style(options, CAIRO_HINT_STYLE_FULL);
		cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_ON);
		cairo_font_options_set_antialias(options, CAIRO_ANTIALIAS_GRAY);
		pango_cairo_context_set_font_options(pango_layout_get_context(layout), options);
		pango_context_set_round_glyph_positions(pango_layout_get_context(layout), TRUE);
		cairo_font_options_destroy(options);
		pango_layout_context_changed(layout);
	}
	PangoFontDescription *font = pango_font_description_new();
	pango_font_description_set_family(font, s->skin.font);
	pango_font_description_set_weight(font, weight);
	pango_font_description_set_absolute_size(font, 11 * PANGO_SCALE);
	pango_layout_set_font_description(layout, font);
	pango_layout_set_text(layout, title, -1);
	pango_layout_set_width(layout, w * PANGO_SCALE);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	pango_layout_set_single_paragraph_mode(layout, TRUE);
	int lw, lh;
	pango_layout_get_pixel_size(layout, &lw, &lh);
	if (center > 0) {
		int right = x + w - lw, middle = (center - lw) / 2;
		x = middle > right ? (right > x ? right : x) : middle > x ? middle : x;
	}
	const float *tc = active ? s->active_title_text : s->inactive_title_text;
	cairo_set_source_rgb(cr, tc[0], tc[1], tc[2]);
	cairo_move_to(cr, x, title_middle(&s->skin, maximized, lh));
	pango_cairo_show_layout(cr, layout);
	pango_font_description_free(font);
	g_object_unref(layout);
}

// ---- a flat skin's frame

static void color(cairo_t *cr, const float c[4])
{
	cairo_set_source_rgba(cr, c[0], c[1], c[2], c[3]);
}

static void white(cairo_t *cr, double alpha)
{
	cairo_set_source_rgba(cr, 1, 1, 1, alpha);
}

// a box with its top corners rounded by R, and its bottom ones by B
static void round_path(cairo_t *cr, double x, double y, double w, double h, double r, double b)
{
	const double q = 1.5707963267948966;
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + r, y + r, r, 2 * q, 3 * q);
	cairo_arc(cr, x + w - r, y + r, r, 3 * q, 4 * q);
	cairo_arc(cr, x + w - b, y + h - b, b, 0, q);
	cairo_arc(cr, x + b, y + h - b, b, q, 2 * q);
	cairo_close_path(cr);
}

// a colour, lighter (AMOUNT above 0) or darker
static void shade(const float c[4], float amount, float out[4])
{
	for (int i = 0; i < 3; ++i)
		out[i] = amount > 0 ? c[i] + (1 - c[i]) * amount : c[i] * (1 + amount);
	out[3] = c[3];
}

// a button shaded from top to bottom, in the active window in its own colour
// with a white symbol; in the others in the title bar's, see-through
static void draw_shaded_button(cairo_t *cr, const struct settings *s, struct wlr_box b, double r,
		enum frame_part part, bool pressed, bool maximized, bool active, const float ink[4])
{
	const struct skin *k = &s->skin;
	const float *own = part == PART_CLOSE ? k->caption_close : part == PART_MAXIMIZE ? k->caption_maximize
			: part == PART_MENU ? k->caption_menu : k->caption_minimize;
	static const float white_ink[4] = {1, 1, 1, 1};
	const bool colored = active && (part == PART_MENU ? k->menu_button : k->colored_buttons);
	// a line of light under it, as if it were set into the bar
	cairo_save(cr);
	cairo_rectangle(cr, b.x, b.y + b.height / 2, b.width, b.height);
	cairo_clip(cr);
	round_path(cr, b.x, b.y + 1, b.width, b.height, r, r);
	round_path(cr, b.x, b.y, b.width, b.height, r, r);
	cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
	white(cr, 0.4);
	cairo_fill(cr);
	cairo_restore(cr);
	cairo_pattern_t *grad = cairo_pattern_create_linear(0, b.y, 0, b.y + b.height);
	round_path(cr, b.x, b.y, b.width, b.height, r, r);
	if (colored) {
		float c[4];
		const float stops[4][2] = {{0, 0.42f}, {0.48f, 0.08f}, {0.55f, 0}, {1, 0.12f}};
		for (int i = 0; i < 4; ++i) {
			shade(own, pressed ? stops[i][1] / 2 - 0.25f : stops[i][1], c);
			cairo_pattern_add_color_stop_rgb(grad, stops[i][0], c[0], c[1], c[2]);
		}
		ink = white_ink;
	} else {
		cairo_pattern_add_color_stop_rgba(grad, 0, 1, 1, 1, pressed ? 0.05 : 0.38);
		cairo_pattern_add_color_stop_rgba(grad, 1, 1, 1, 1, pressed ? 0.2 : 0.04);
	}
	cairo_set_source(cr, grad);
	cairo_pattern_destroy(grad);
	cairo_fill(cr);
	double in = r > 0.5 ? r - 0.5 : 0;
	round_path(cr, b.x + 0.5, b.y + 0.5, b.width - 1, b.height - 1, in, in);
	if (colored) {
		float c[4];
		shade(own, -0.55f, c);
		color(cr, c);
	} else {
		cairo_set_source_rgba(cr, ink[0], ink[1], ink[2], 0.6);
	}
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);

	// the symbols: 9 pixels high around the middle one, 7 in a small button
	const int x = b.x + b.width / 2, y = b.y + b.height / 2;
	const int n = b.width >= 17 && b.height >= 15 ? 4 : 3;
	color(cr, ink);
	switch (part) {
	case PART_CLOSE:
		cairo_set_line_width(cr, 2);
		cairo_move_to(cr, x - n, y - n);
		cairo_line_to(cr, x + n + 1, y + n + 1);
		cairo_move_to(cr, x + n + 1, y - n);
		cairo_line_to(cr, x - n, y + n + 1);
		cairo_stroke(cr);
		break;
	case PART_MAXIMIZE:
		if (maximized) { // two windows, one behind the other
			fill(cr, ink, x - n + 2, y - n, 2 * n, 2);
			fill(cr, ink, x + n + 1, y - n + 2, 1, n);
			fill(cr, ink, x - n - 1, y - 1, 2 * n, 2);
			cairo_rectangle(cr, x - n - 0.5, y - 0.5, 2 * n - 1, n + 1);
		} else {
			fill(cr, ink, x - n - 1, y - n, 2 * n + 3, 2);
			cairo_rectangle(cr, x - n - 0.5, y - n + 0.5, 2 * n + 2, 2 * n);
		}
		cairo_set_line_width(cr, 1);
		color(cr, ink);
		cairo_stroke(cr);
		break;
	case PART_MENU:
		cairo_move_to(cr, x - 3, y - 2);
		cairo_line_to(cr, x + 4, y - 2);
		cairo_line_to(cr, x + 0.5, y + 3);
		cairo_close_path(cr);
		cairo_fill(cr);
		break;
	default:
		fill(cr, ink, x - n, y + n - 1, 2 * n + 1, 2);
		break;
	}
}

static void draw_flat_button(cairo_t *cr, const struct settings *s, int fw, enum frame_part part,
		bool pressed, bool maximized, bool active, const float ink[4])
{
	struct wlr_box b = button_box(&s->skin, fw, maximized, part);
	double r = s->skin.button_radius;
	if (r > b.height / 2.0)
		r = b.height / 2.0;
	if (s->skin.colored_buttons || s->skin.solid) {
		draw_shaded_button(cr, s, b, r, part, pressed, maximized, active, ink);
		return;
	}
	round_path(cr, b.x, b.y, b.width, b.height, r, r);
	white(cr, pressed ? 0.22 : 0.08);
	cairo_fill(cr);
	r = r > 0.5 ? r - 0.5 : 0;
	round_path(cr, b.x + 0.5, b.y + 0.5, b.width - 1, b.height - 1, r, r);
	white(cr, 0.16);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	// the symbol: thin round-ended lines around the button's middle
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
	double x = b.x + b.width / 2, y = b.y + b.height / 2;
	color(cr, ink);
	switch (part) {
	case PART_CLOSE:
		cairo_set_line_width(cr, 1.2);
		cairo_move_to(cr, x - 3, y - 3);
		cairo_line_to(cr, x + 3, y + 3);
		cairo_move_to(cr, x + 3, y - 3);
		cairo_line_to(cr, x - 3, y + 3);
		break;
	case PART_MAXIMIZE:
		if (maximized) { // two windows, one behind the other
			round_path(cr, x - 3.5, y - 1.5, 5, 5, 1.2, 1.2);
			cairo_new_sub_path(cr);
			cairo_move_to(cr, x - 1.5, y - 3.5);
			cairo_arc(cr, x + 2, y - 2, 1.5, -1.5707963267948966, 0);
			cairo_line_to(cr, x + 3.5, y + 1.5);
		} else {
			round_path(cr, x - 3.5, y - 3.5, 7, 7, 1.6, 1.6);
		}
		break;
	default:
		cairo_move_to(cr, x - 3.5, y + 2.5);
		cairo_line_to(cr, x + 3.5, y + 2.5);
		break;
	}
	cairo_stroke(cr);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_MITER);
}

// a frame as wide as its border: a line outside, a lighter edge within it,
// and a line around the program
static void draw_solid_frame(cairo_t *cr, const struct skin *k, int fw, int fh, double r, bool active)
{
	const int b = k->border, top = frame_top(k);
	double in = r > 1.5 ? r - 1.5 : 0;
	round_path(cr, 1.5, 1.5, fw - 3, fh - 3, in, 0);
	cairo_set_source_rgba(cr, k->frame_edge[0], k->frame_edge[1], k->frame_edge[2], active ? 0.75 : 0.25);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_rectangle(cr, b - 0.5, top - 0.5, fw - 2 * b + 1, fh - top - b + 1);
	cairo_set_source_rgba(cr, k->frame_inner[0], k->frame_inner[1], k->frame_inner[2], active ? 1 : 0.6);
	cairo_stroke(cr);
	round_path(cr, 0.5, 0.5, fw - 1, fh - 1, r > 0.5 ? r - 0.5 : 0, 0);
	color(cr, active ? k->frame_active : k->frame_inactive);
	cairo_stroke(cr);
}

static void draw_flat(struct view *view, cairo_t *cr, int fw, int fh, const char *title, bool with_title)
{
	const struct settings *s = &view->server->settings;
	const struct skin *k = &s->skin;
	bool active = view->frame_active;
	double r = corner_radius(view);

	cairo_set_antialias(cr, CAIRO_ANTIALIAS_DEFAULT);
	round_path(cr, 0, 0, fw, fh, r, 0);
	if (with_title) {
		const float *c1 = active ? s->active_title : s->inactive_title;
		const float *c2 = active ? s->active_title2 : s->inactive_title2;
		cairo_pattern_t *grad = k->solid ? cairo_pattern_create_linear(0, 2, 0, frame_top(k) - 3)
				: cairo_pattern_create_linear(k->border, 0, fw - k->border, 0);
		cairo_pattern_add_color_stop_rgb(grad, 0, c1[0], c1[1], c1[2]);
		cairo_pattern_add_color_stop_rgb(grad, 1, c2[0], c2[1], c2[2]);
		cairo_set_source(cr, grad);
		cairo_pattern_destroy(grad);
	} else {
		const float *c = !k->solid ? s->face : active ? s->active_title2 : s->inactive_title2;
		cairo_set_source_rgb(cr, c[0], c[1], c[2]);
	}
	cairo_fill(cr);
	if (k->solid) {
		draw_solid_frame(cr, k, fw, fh, r, active);
	} else {
		// the line around it
		double half = k->border / 2.0;
		round_path(cr, half, half, fw - k->border, fh - k->border, r > half ? r - half : 0, 0);
		color(cr, active ? k->frame_active : k->frame_inactive);
		cairo_set_line_width(cr, k->border);
		cairo_stroke(cr);
	}
	if (!with_title)
		return;

	const float *ink = active ? s->active_title_text : s->inactive_title_text;
	enum frame_part pressed = view->frame_pressed;
	draw_flat_button(cr, s, fw, PART_MINIMIZE, pressed == PART_MINIMIZE, view->maximized, active, ink);
	draw_flat_button(cr, s, fw, PART_MAXIMIZE, pressed == PART_MAXIMIZE, view->maximized, active, ink);
	draw_flat_button(cr, s, fw, PART_CLOSE, pressed == PART_CLOSE, view->maximized, active, ink);

	int text_x = k->border + 22, room = button_box(k, fw, view->maximized, PART_MINIMIZE).x - 6;
	if (k->menu_button) {
		struct wlr_box m = button_box(k, fw, view->maximized, PART_MENU);
		draw_flat_button(cr, s, fw, PART_MENU, pressed == PART_MENU, view->maximized, active, ink);
		text_x = m.x + m.width + 6;
		draw_title(cr, s, active, view->maximized, title, text_x, room - text_x, k->title_centered ? fw : 0, PANGO_WEIGHT_BOLD);
		return;
	}
	// a dot: filled in the active window, hollow in the others
	double dx = k->border + 13, dy = k->border + k->title / 2.0;
	cairo_new_sub_path(cr);
	if (active) {
		cairo_arc(cr, dx, dy, 3, 0, 6.283185307179586);
		color(cr, k->accent);
		cairo_fill(cr);
	} else {
		cairo_arc(cr, dx, dy, 2.5, 0, 6.283185307179586);
		color(cr, ink);
		cairo_set_line_width(cr, 1);
		cairo_stroke(cr);
	}
	draw_title(cr, s, active, view->maximized, title, text_x, room - text_x, k->title_centered ? fw : 0, PANGO_WEIGHT_SEMIBOLD);
}

// ---- a square skin's frame (NeXTSTEP's)

// a box with a light edge at its top and left and a dark one opposite
static void raised(cairo_t *cr, const float face[4], const float tl[4], const float br[4], int x, int y, int w, int h)
{
	fill(cr, br, x, y, w, h);
	fill(cr, tl, x, y, w - 1, h - 1);
	fill(cr, face, x + 1, y + 1, w - 2, h - 2);
}

// a button is 15x15 with its black edge; its symbol 12x12, inside the bevel
static void draw_square_button(cairo_t *cr, const struct settings *s, int fw, enum frame_part part,
		bool pressed, bool maximized)
{
	// # black, d dark gray
	static const char *const closing[12] = {
		"............", ".#d......d#.", ".d#d....d#d.", "..d#d..d#d..", "...d#dd#d...", "....d##d....",
		"....d##d....", "...d#dd#d...", "..d#d..d#d..", ".d#d....d#d.", ".#d......d#.", "............",
	};
	static const char *const minimize[12] = { // a small window
		"............", ".##########.", ".##########.", ".##########.", ".#........#.", ".#........#.",
		".#........#.", ".#........#.", ".#........#.", ".#........#.", ".##########.", "............",
	};
	// (NeXTSTEP has none: a big window behind a small one, and the other way round)
	static const char *const maximize[12] = {
		"............", ".##########.", ".#dddddddd#.", ".#dddddddd#.", ".#dddddddd#.", ".#dddd#####.",
		".#dddd#...#.", ".#dddd#...#.", ".#dddd#...#.", ".#dddd#...#.", ".##########.", "............",
	};
	static const char *const restore[12] = {
		"............", ".##########.", ".#........#.", ".#........#.", ".#........#.", ".#....#####.",
		".#....#ddd#.", ".#....#ddd#.", ".#....#ddd#.", ".#....#ddd#.", ".##########.", "............",
	};
	const struct wlr_box b = button_box(&s->skin, fw, maximized, part);
	fill(cr, s->dark, b.x, b.y, b.width, b.height);
	raised(cr, pressed ? s->highlight : s->face, pressed ? s->shadow : s->highlight, pressed ? s->highlight : s->shadow,
			b.x, b.y, b.width - 1, b.height - 1);
	const char *const *rows = part == PART_CLOSE ? closing : part == PART_MINIMIZE ? minimize : maximized ? restore : maximize;
	const int gx = b.x + (b.width - 1 - 12) / 2, gy = b.y + (b.height - 1 - 12) / 2;
	for (int y = 0; y < 12; ++y)
		for (int x = 0; x < 12; ++x)
			if (rows[y][x] != '.')
				fill(cr, rows[y][x] == '#' ? s->dark : s->shadow, gx + x, gy + y, 1, 1);
}

static void draw_square(struct view *view, cairo_t *cr, int fw, int fh, const char *title, bool with_title)
{
	const struct settings *s = &view->server->settings;
	const struct skin *k = &s->skin;
	const bool active = view->frame_active;
	const int b = k->border, low = frame_bottom(k);

	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	fill(cr, s->dark, 0, 0, fw, fh);

	// the bar along the bottom, with a groove where each corner begins
	const int by = fh - low, bh = low - b, bw = fw - 2 * b;
	const int end = bw > 3 * RESIZE_END ? RESIZE_END : bw / 3;
	fill(cr, s->face, b, by, bw, bh);
	fill(cr, s->shadow, b, by, bw, 1);
	fill(cr, s->highlight, b, by + 1, bw, 1);
	for (int i = 0; i < 2; ++i) {
		const int x = i ? fw - b - end - 2 : b + end;
		fill(cr, s->shadow, x, by + 2, 1, bh - 2);
		fill(cr, s->highlight, x + 1, by + 2, 1, bh - 2);
	}
	if (!with_title)
		return;

	// the title bar, with a black line under it
	const float *face = active ? s->active_title : s->inactive_title;
	raised(cr, face, active ? s->light : s->highlight, s->shadow, b, b, bw, k->title - 1);

	const enum frame_part pressed = view->frame_pressed;
	draw_square_button(cr, s, fw, PART_MINIMIZE, pressed == PART_MINIMIZE, view->maximized);
	draw_square_button(cr, s, fw, PART_MAXIMIZE, pressed == PART_MAXIMIZE, view->maximized);
	draw_square_button(cr, s, fw, PART_CLOSE, pressed == PART_CLOSE, view->maximized);

	const struct wlr_box left = button_box(k, fw, view->maximized, PART_MAXIMIZE);
	const int text_x = left.x + left.width + 6, room = button_box(k, fw, view->maximized, PART_CLOSE).x - 6;
	draw_title(cr, s, active, view->maximized, title, text_x, room - text_x, k->title_centered ? fw : 0, PANGO_WEIGHT_BOLD);
}

// (in frame coordinates; each strip is drawn through its own window on them)
static void draw(struct view *view, cairo_t *cr, int fw, int fh, const char *title, bool with_title)
{
	const struct settings *s = &view->server->settings;
	const struct skin *k = &s->skin;
	bool active = view->frame_active;
	if (k->flat) {
		draw_flat(view, cr, fw, fh, title, with_title);
		return;
	}
	if (k->square) {
		draw_square(view, cr, fw, fh, title, with_title);
		return;
	}

	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);

	// the border: bevel, then the face ring inside it
	const float *tl0 = s->highlight, *tl1 = s->light, *br1 = s->shadow, *br0 = s->dark;
	fill(cr, tl0, 0, 0, fw, 1);
	fill(cr, tl0, 0, 0, 1, fh);
	fill(cr, tl1, 1, 1, fw - 2, 1);
	fill(cr, tl1, 1, 1, 1, fh - 2);
	fill(cr, br1, 1, fh - 2, fw - 2, 1);
	fill(cr, br1, fw - 2, 1, 1, fh - 2);
	fill(cr, br0, 0, fh - 1, fw, 1);
	fill(cr, br0, fw - 1, 0, 1, fh);
	int ring = k->border - 2;
	fill(cr, s->face, 2, 2, fw - 4, ring);                      // top
	fill(cr, s->face, 2, fh - k->border, fw - 4, ring);         // bottom
	fill(cr, s->face, 2, 2, ring, fh - 4);                      // left
	fill(cr, s->face, fw - k->border, 2, ring, fh - 4);         // right
	if (!with_title)
		return;

	// the title bar: a gradient from left to right
	int tx = k->border, ty = k->border, tw = fw - 2 * k->border, th = k->title;
	const float *c1 = active ? s->active_title : s->inactive_title;
	const float *c2 = active ? s->active_title2 : s->inactive_title2;
	cairo_pattern_t *grad = cairo_pattern_create_linear(tx, 0, tx + tw, 0);
	cairo_pattern_add_color_stop_rgb(grad, 0, c1[0], c1[1], c1[2]);
	cairo_pattern_add_color_stop_rgb(grad, 1, c2[0], c2[1], c2[2]);
	cairo_set_source(cr, grad);
	cairo_rectangle(cr, tx, ty, tw, th);
	cairo_fill(cr);
	cairo_pattern_destroy(grad);

	// the buttons
	enum frame_part pressed = view->frame_pressed;
	draw_button(cr, s, fw, PART_MINIMIZE, pressed == PART_MINIMIZE, view->maximized);
	draw_button(cr, s, fw, PART_MAXIMIZE, pressed == PART_MAXIMIZE, view->maximized);
	draw_button(cr, s, fw, PART_CLOSE, pressed == PART_CLOSE, view->maximized);

	int text_x = tx + 4;
	draw_title(cr, s, active, view->maximized, title, text_x, button_box(k, fw, view->maximized, PART_MINIMIZE).x - 4 - text_x, 0, PANGO_WEIGHT_BOLD);
}

// ------------------------------------------------------------ create, update

void frame_destroy(struct view *view)
{
	if (view->frame_tree)
		wlr_scene_node_destroy(&view->frame_tree->node);
	view->frame_tree = NULL;
	for (int i = 0; i < 4; ++i)
		view->frame[i] = NULL;
	view->resize_zone = NULL;
	free(view->frame_title);
	view->frame_title = NULL;
	view->frame_w = view->frame_h = 0;
}

void frame_update(struct view *view)
{
#ifdef WAYLAND95_TEST_BREAK_SSD // tests/selftest.sh: proves the frame tests catch it
	view->ssd = false;
#endif
	if (!view->ssd || !view->scene_tree) {
		if (view->frame_tree)
			frame_destroy(view);
		return;
	}
	if (!view->frame_tree) {
		view->frame_tree = wlr_scene_tree_create(view->scene_tree);
		wlr_scene_node_lower_to_bottom(&view->frame_tree->node); // behind the program
		static const float clear[4] = {0, 0, 0, 0};
		view->resize_zone = wlr_scene_rect_create(view->frame_tree, 1, 1, clear);
		for (int i = 0; i < 4; ++i)
			view->frame[i] = wlr_scene_buffer_create(view->frame_tree, NULL);
		view->frame_w = view->frame_h = 0;
	}
	wlr_scene_node_set_enabled(&view->frame_tree->node, !view->fullscreen);
	if (view->fullscreen)
		return;

	struct wlr_box geo;
	view_geometry(view, &geo);
	if (geo.width <= 0 || geo.height <= 0)
		return;
	const char *title = view_title(view);
	int scale = displays_frame_scale(view->server);
	bool same = geo.width == view->frame_w && geo.height == view->frame_h && scale == view->frame_scale
			&& view->frame_drawn_active == view->frame_active
			&& view->frame_drawn_pressed == view->frame_pressed
			&& view->frame_maximized == view->maximized
			&& view->frame_title && strcmp(view->frame_title, title) == 0;
	if (same)
		return;
	// (the edges only change with the size)
	// (or, a flat skin's line, with whether the window is the active one)
	bool edges = geo.width != view->frame_w || geo.height != view->frame_h || scale != view->frame_scale
			|| ((skin_of(view)->flat || skin_of(view)->square) && (view->frame_drawn_active != view->frame_active));
	view->frame_scale = scale;
	view->frame_w = geo.width;
	view->frame_h = geo.height;
	view->frame_drawn_active = view->frame_active;
	view->frame_drawn_pressed = view->frame_pressed;
	view->frame_maximized = view->maximized;
	free(view->frame_title);
	view->frame_title = strdup(title);

	int fw, fh;
	frame_size(view, &fw, &fh);
	const struct skin *k = skin_of(view);
	const int border = k->border, top = frame_top(k), low = frame_bottom(k), margin = k->resize_margin;
	wlr_scene_node_set_position(&view->frame_tree->node, -border, -top);
	wlr_scene_node_set_position(&view->resize_zone->node, -margin, -margin);
	// no resizing from the edges of a maximized window
	wlr_scene_node_set_enabled(&view->resize_zone->node, !view->maximized);
	wlr_scene_rect_set_size(view->resize_zone, fw + 2 * margin, fh + 2 * margin);

	// the strips: top (with the title bar), bottom, left, right
	const struct wlr_box strips[4] = {
		{0, 0, fw, top},
		{0, fh - low, fw, low},
		{0, top, border, fh - top - low},
		{fw - border, top, border, fh - top - low},
	};
	for (int i = 0; i < (edges ? 4 : 1); ++i) {
		const struct wlr_box *b = &strips[i];
		struct frame_buffer *fb = calloc(1, sizeof(*fb));
		// (drawn finer on a scaled display: sharp title text and edges)
		fb->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, b->width * scale, b->height * scale);
		if (cairo_surface_status(fb->surface) != CAIRO_STATUS_SUCCESS) {
			wlr_log(WLR_ERROR, "can't draw a %dx%d frame", fw, fh);
			cairo_surface_destroy(fb->surface);
			free(fb);
			return;
		}
		wlr_buffer_init(&fb->base, &fb_impl, b->width * scale, b->height * scale);
		cairo_t *cr = cairo_create(fb->surface);
		cairo_scale(cr, scale, scale);
		cairo_translate(cr, -b->x, -b->y);
		draw(view, cr, fw, fh, title, i == 0);
		cairo_destroy(cr);
		cairo_surface_flush(fb->surface);
		wlr_scene_node_set_position(&view->frame[i]->node, b->x, b->y);
		wlr_scene_buffer_set_buffer(view->frame[i], &fb->base);
		wlr_scene_buffer_set_dest_size(view->frame[i], b->width, b->height);
		// every pixel of a strip is drawn: nothing behind it shows, but
		// past the top's rounded corners
		pixman_region32_t opaque;
		int r = i == 0 ? corner_radius(view) : 0;
		if (r > 0 && b->width > 2 * r) {
			pixman_region32_init_rect(&opaque, r, 0, b->width - 2 * r, b->height);
			if (b->height > r)
				pixman_region32_union_rect(&opaque, &opaque, 0, r, b->width, b->height - r);
		} else if (r > 0) {
			pixman_region32_init(&opaque);
		} else {
			pixman_region32_init_rect(&opaque, 0, 0, b->width, b->height);
		}
		wlr_scene_buffer_set_opaque_region(view->frame[i], &opaque);
		pixman_region32_fini(&opaque);
		wlr_buffer_drop(&fb->base); // the scene holds it now
	}
}

// another skin: the windows' frames keep their outer corner where it was
// (the title bar never goes off the screen), and maximized and snapped
// windows fill what the new frame leaves
void frame_metrics_changed(struct server *server, const struct skin *before)
{
	const struct skin *now = &server->settings.skin;
	int dx = now->border - before->border, dy = frame_top(now) - frame_top(before);
	if (!dx && !dy)
		return;
	struct view *view;
	wl_list_for_each(view, &server->views, link) {
		if (!view->ssd)
			continue;
		if (view->maximized || view->fullscreen || view->snap_edge) {
			if (view->saved.width > 0) {
				view->saved.x += dx;
				view->saved.y += dy;
			}
		} else {
			view_move(view, view->x + dx, view->y + dy);
		}
	}
	view_arrange_all(server);
	input_refresh_pointer(server);
}

void frame_set_pressed(struct view *view, enum frame_part part)
{
	if (view->frame_pressed == part)
		return;
	view->frame_pressed = part;
	frame_update(view);
}

// ------------------------------------------------------------ hit testing

enum frame_part frame_part_at(struct view *view, double lx, double ly, uint32_t *edges)
{
	*edges = WLR_EDGE_NONE;
	if (!view->ssd || view->fullscreen || view->frame_w <= 0)
		return PART_NONE;
	int fw, fh;
	frame_size(view, &fw, &fh);
	const struct skin *k = skin_of(view);
	const int border = k->border;
	// frame coordinates
	double fx = lx - (view->x - border), fy = ly - (view->y - frame_top(k));
	int m = view->maximized ? 0 : k->resize_margin;
	if (fx < -m || fy < -m || fx >= fw + m || fy >= fh + m)
		return PART_NONE;

	// past a rounded corner, where the window isn't drawn: its corner to resize by
	const double r = corner_radius(view);
	bool past_corner = false;
	if (r > 0 && fy < r && (fx < r || fx >= fw - r)) {
		double cx = fx < r ? r - fx : fx - (fw - r), cy = r - fy;
		past_corner = cx * cx + cy * cy > r * r;
	}

	// the title bar and its buttons
	if (!past_corner && fx >= border && fx < fw - border && fy >= border && fy < frame_top(k)) {
		static const enum frame_part buttons[] = {PART_CLOSE, PART_MAXIMIZE, PART_MINIMIZE, PART_MENU};
		for (int i = 0; i < (k->menu_button ? 4 : 3); ++i) {
			struct wlr_box b = button_box(k, fw, view->maximized, buttons[i]);
			if (fx >= b.x && fx < b.x + b.width && fy >= b.y && fy < b.y + b.height)
				return buttons[i];
		}
		return PART_TITLE;
	}
	if (view->maximized)
		return PART_TITLE; // the border of a maximized window: nothing to resize

	bool left = fx < border, right = fx >= fw - border;
	bool top = fy < border || past_corner, bottom = fy >= fh - frame_bottom(k);
	if (!left && !right && !top && !bottom)
		return PART_NONE; // inside (the program's hole)
	// near a corner, an edge resizes both ways
	if (top || bottom) {
		const int corner = bottom && k->square ? border + RESIZE_END : CORNER;
		left = left || fx < corner;
		right = right || fx >= fw - corner;
	}
	if (left || right) {
		top = top || fy < CORNER;
		bottom = bottom || fy >= fh - CORNER;
	}
	*edges = (left ? WLR_EDGE_LEFT : 0) | (right ? WLR_EDGE_RIGHT : 0)
			| (top ? WLR_EDGE_TOP : 0) | (bottom ? WLR_EDGE_BOTTOM : 0);
	return PART_EDGE;
}

const char *frame_cursor(enum frame_part part, uint32_t edges)
{
	if (part != PART_EDGE)
		return "default";
	switch (edges) {
	case WLR_EDGE_TOP: return "n-resize";
	case WLR_EDGE_BOTTOM: return "s-resize";
	case WLR_EDGE_LEFT: return "w-resize";
	case WLR_EDGE_RIGHT: return "e-resize";
	case WLR_EDGE_TOP | WLR_EDGE_LEFT: return "nw-resize";
	case WLR_EDGE_TOP | WLR_EDGE_RIGHT: return "ne-resize";
	case WLR_EDGE_BOTTOM | WLR_EDGE_LEFT: return "sw-resize";
	case WLR_EDGE_BOTTOM | WLR_EDGE_RIGHT: return "se-resize";
	default: return "default";
	}
}

// ------------------------------------------- where a dragged window will snap

// Win95 draws the rectangle a window is being dragged to as a thick
// halftone (every other pixel) outline: the same here, in black and white
// (seen on any background), around the half of the screen a window will
// snap to when let go (input.c)
#define SNAP_OUTLINE 4

void snap_outline_show(struct server *server, const struct wlr_box *box)
{
	if (!box || box->width < 2 * SNAP_OUTLINE || box->height < 2 * SNAP_OUTLINE) {
		if (server->snap_drawn.width) {
			wlr_scene_node_set_enabled(&server->layer_snap->node, false);
			server->snap_drawn = (struct wlr_box){0};
		}
		return;
	}
	if (wlr_box_equal(box, &server->snap_drawn))
		return;
	server->snap_drawn = *box;
	const struct wlr_box strips[4] = {
		{box->x, box->y, box->width, SNAP_OUTLINE},
		{box->x, box->y + box->height - SNAP_OUTLINE, box->width, SNAP_OUTLINE},
		{box->x, box->y + SNAP_OUTLINE, SNAP_OUTLINE, box->height - 2 * SNAP_OUTLINE},
		{box->x + box->width - SNAP_OUTLINE, box->y + SNAP_OUTLINE, SNAP_OUTLINE, box->height - 2 * SNAP_OUTLINE},
	};
	for (int i = 0; i < 4; ++i) {
		const struct wlr_box *b = &strips[i];
		if (!server->snap_outline[i]) {
			server->snap_outline[i] = wlr_scene_buffer_create(server->layer_snap, NULL);
			// (its pixels stay pixels on a scaled display)
			wlr_scene_buffer_set_filter_mode(server->snap_outline[i], WLR_SCALE_FILTER_NEAREST);
		}
		struct frame_buffer *fb = calloc(1, sizeof(*fb));
		fb->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, b->width, b->height);
		if (cairo_surface_status(fb->surface) != CAIRO_STATUS_SUCCESS) {
			cairo_surface_destroy(fb->surface);
			free(fb);
			return;
		}
		wlr_buffer_init(&fb->base, &fb_impl, b->width, b->height);
		cairo_surface_flush(fb->surface);
		unsigned char *data = cairo_image_surface_get_data(fb->surface);
		int stride = cairo_image_surface_get_stride(fb->surface);
		for (int y = 0; y < b->height; ++y) {
			uint32_t *row = (uint32_t *)(data + y * stride);
			// (the checks line up across the strips: by screen position)
			for (int x = 0; x < b->width; ++x)
				row[x] = ((b->x + x + b->y + y) & 1) ? 0xffffffff : 0xff000000;
		}
		cairo_surface_mark_dirty(fb->surface);
		wlr_scene_node_set_position(&server->snap_outline[i]->node, b->x, b->y);
		wlr_scene_buffer_set_buffer(server->snap_outline[i], &fb->base);
		wlr_scene_buffer_set_dest_size(server->snap_outline[i], b->width, b->height);
		wlr_buffer_drop(&fb->base); // the scene holds it now
	}
	wlr_scene_node_set_enabled(&server->layer_snap->node, true);
}
