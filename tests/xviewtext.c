#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/panel.h>

/* XView text items as Qt line edits (src/xview_qt/libxview/panel/p_txt.c):
 * typing reaches PANEL_VALUE, Return runs the notify proc and moves the
 * caret, a PANEL_ALL notify proc can refuse a character, a masked item is a
 * password field and values the program sets show. Needs WM_TAKE_FOCUS
 * (our Xlib sends it when the frame is activated). */
static Panel_item a, b, s;
static int notes_a, notes_b;
static Panel_setting note (Panel_item item, Event *event)
{
  if (item == a) { notes_a++; printf ("notify a '%c' value \"%s\"\n", event_action (event) < 128 ? event_action (event) : '?', (char *) xv_get (a, PANEL_VALUE)); }
  if (item == b) { notes_b++; if (event_action (event) == 'x') { printf ("refused x\n"); return PANEL_NONE; } }
  return panel_text_notify (item, event);
}
static void done (void)
{
  int ok = !strcmp ((char *) xv_get (a, PANEL_VALUE), "hi") && notes_a == 1
           && !strcmp ((char *) xv_get (b, PANEL_VALUE), "ab")
           && !strcmp ((char *) xv_get (s, PANEL_VALUE), "programq");
  printf ("final a \"%s\" b \"%s\" s \"%s\" notes a %d b %d\n", (char *) xv_get (a, PANEL_VALUE), (char *) xv_get (b, PANEL_VALUE), (char *) xv_get (s, PANEL_VALUE), notes_a, notes_b);
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
}
static Notify_value tick (Notify_client c, int w) { done (); return NOTIFY_DONE; }
static Notify_value later (Notify_client c, int w) { xv_set (s, PANEL_VALUE, "program", NULL); return NOTIFY_DONE; }
int main (int argc, char **argv)
{
  setenv ("MOTIFQT_SCRIPT", "wait 1000; key h; wait 50; key i; wait 200; key Return; wait 300;"
          " key a; wait 50; key x; wait 50; key b; wait 300; key Tab; wait 300; key q", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  Frame frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "texts", NULL);
  Panel panel = xv_create (frame, PANEL, NULL);
  a = xv_create (panel, PANEL_TEXT, PANEL_LABEL_STRING, "Name:", PANEL_VALUE_DISPLAY_LENGTH, 16, PANEL_NOTIFY_PROC, note, NULL);
  b = xv_create (panel, PANEL_TEXT, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "No x:", PANEL_VALUE_DISPLAY_LENGTH, 16, PANEL_NOTIFY_LEVEL, PANEL_ALL, PANEL_NOTIFY_PROC, note, NULL);
  s = xv_create (panel, PANEL_TEXT, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Secret:", PANEL_VALUE_DISPLAY_LENGTH, 16, PANEL_MASK_CHAR, '*', NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "OK", NULL);
  window_fit (panel);
  window_fit (frame);
  static struct itimerval t1 = {{0,0},{0,300000}}, t2 = {{0,0},{3,0}};
  notify_set_itimer_func ((Notify_client) &t1, later, ITIMER_REAL, &t1, NULL);
  notify_set_itimer_func ((Notify_client) &t2, tick, ITIMER_REAL, &t2, NULL);
  xv_main_loop (frame);
  return 0;
}
