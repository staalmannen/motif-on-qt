/* XView regression test: the genuine XView library on our Xlib. Panel
 * items, a canvas drawn with Xlib, a menu, glyph-font marks (check boxes)
 * and the notifier; the test script clicks Quit, whose callback ends
 * xv_main_loop. Written in XView's own style. */
#include <stdio.h>
#include <stdlib.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/canvas.h>
#include <xview/xv_xrect.h>

static Frame frame;
static int quit_clicked = 0;

static void quit_proc (Panel_item item, Event *event)
{
  quit_clicked = 1;
  xv_destroy_safe (frame);
}

static void repaint (Canvas canvas, Xv_Window pw, Display *dpy, Window xwin, Xv_xrectlist *area)
{
  GC gc = DefaultGC (dpy, DefaultScreen (dpy));
  XDrawRectangle (dpy, xwin, gc, 10, 10, 100, 40);
  XDrawString (dpy, xwin, gc, 20, 35, "XView on Qt", 11);
}

int main (int argc, char **argv)
{
  Panel panel;
  Menu menu;
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "XView test", NULL);
  panel = xv_create (frame, PANEL, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Quit", PANEL_NOTIFY_PROC, quit_proc, NULL);
  menu = xv_create (XV_NULL, MENU, MENU_STRINGS, "Open", "Save", NULL, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "File", PANEL_ITEM_MENU, menu, NULL);
  xv_create (panel, PANEL_TEXT, PANEL_LABEL_STRING, "Name:", PANEL_VALUE, "text",
             PANEL_VALUE_DISPLAY_LENGTH, 12, NULL);
  xv_create (panel, PANEL_CHECK_BOX, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Options:",
             PANEL_CHOICE_STRINGS, "One", "Two", NULL, PANEL_VALUE, 1, NULL);
  xv_create (panel, PANEL_SLIDER, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Level:",
             PANEL_MIN_VALUE, 0, PANEL_MAX_VALUE, 100, PANEL_VALUE, 40, NULL);
  window_fit (panel);
  xv_create (frame, CANVAS, WIN_BELOW, panel, XV_X, 0, XV_WIDTH, 200, XV_HEIGHT, 70,
             CANVAS_X_PAINT_WINDOW, TRUE, CANVAS_REPAINT_PROC, repaint, NULL);
  window_fit (frame);
  xv_main_loop (frame);
  printf ("quit through the button: %s\n", quit_clicked ? "yes" : "no");
  return quit_clicked ? 0 : 1;
}
