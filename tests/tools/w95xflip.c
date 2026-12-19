// X11 windows that change kind before they're shown (tests/run.sh, x11):
// one made as an ordinary window and then made a menu (override-redirect),
// as ImageMagick's display does, and one made as a menu and then made an
// ordinary window. The menu is a green 120x60 square at 300,300; the window
// is titled XFLIP. Both stay up until the program is killed.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>

static xcb_window_t make(xcb_connection_t *c, xcb_screen_t *s, int x, int y, uint32_t pixel, uint32_t override)
{
	xcb_window_t w = xcb_generate_id(c);
	uint32_t values[] = {pixel, override};
	xcb_create_window(c, XCB_COPY_FROM_PARENT, w, s->root, x, y, 120, 60, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
			s->root_visual, XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT, values);
	return w;
}

int main(void)
{
	xcb_connection_t *c = xcb_connect(NULL, NULL);
	if (xcb_connection_has_error(c)) {
		fprintf(stderr, "w95xflip: no X11 display\n");
		return 1;
	}
	xcb_screen_t *s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
	uint32_t on = 1, off = 0;

	xcb_window_t menu = make(c, s, 300, 300, 0x00aa00, 0);
	xcb_window_t window = make(c, s, 600, 300, 0x0000cc, 1);
	xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, 5, "XFLIP");
	xcb_flush(c);
	usleep(300 * 1000); // (the compositor has seen each as the first kind)

	xcb_change_window_attributes(c, menu, XCB_CW_OVERRIDE_REDIRECT, &on);
	xcb_change_window_attributes(c, window, XCB_CW_OVERRIDE_REDIRECT, &off);
	xcb_map_window(c, menu);
	xcb_map_window(c, window);
	xcb_flush(c);
	printf("w95xflip: shown\n");
	fflush(stdout);
	while (!xcb_connection_has_error(c))
		pause();
	return 0;
}
