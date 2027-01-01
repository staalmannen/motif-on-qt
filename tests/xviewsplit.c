/* XView regression test: a split panel has the items' Qt widgets in each of
 * its views. Everything here is done in the second view; joining the views
 * leaves the first one working. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/openwin.h>
#include <xview/scrollbar.h>

static Frame frame;
static Panel panel;
static Panel_item name, list;
static char log_[1000];

static void note (const char *s)
{
  sprintf (log_ + strlen (log_), "%s ", s);
}
static Panel_setting text_proc (Panel_item item, Event *event)
{
  note ((char *) xv_get (item, PANEL_VALUE));
  return PANEL_NONE;
}
static void count_proc (Panel_item item, Event *event)
{
  char s[40];
  sprintf (s, "count=%d", (int) xv_get (item, PANEL_VALUE));
  note (s);
}
static int list_proc (Panel_item item, char *string, Xv_opaque data, Panel_list_op op, Event *event, int row)
{
  if (op == PANEL_LIST_OP_SELECT) note (string);
  return XV_OK;
}
static void check_proc (Panel_item item, int value, Event *event)
{
  note (value == 3 ? "both" : "?");
}
static void join (Panel_item item, Event *event)
{
  Xv_opaque view = xv_get (panel, OPENWIN_NTH_VIEW, 1);
  note (view ? "join" : "once");
  if (view) xv_destroy_safe (view);
}
/* the program changes values: both views follow (see the picture) */
static Notify_value change (Notify_client c, int which)
{
  xv_set (name, PANEL_VALUE, "set", NULL);
  xv_set (list, PANEL_LIST_INSERT, 1, PANEL_LIST_STRING, 1, "new", NULL);
  return NOTIFY_DONE;
}
static Notify_value finish (Notify_client c, int which)
{
  xv_destroy_safe (frame);
  return NOTIFY_DONE;
}

int main (int argc, char **argv)
{
  const char *expect = "hi both count=4 hio beta join abc once ";
  struct itimerval t = { { 0, 0 }, { 9, 0 } }, t2 = { { 0, 0 }, { 5, 500000 } };
  alarm (25);
  /* the second view starts at y 210 */
  setenv ("MOTIFQT_SCRIPT",
          "wait 1000; click screen 1 70 223; wait 200; key h; key i; wait 200; key Return; wait 200;"
          " click screen 1 273 222; wait 200; click screen 1 107 256; wait 300;"
          " click screen 1 70 262; wait 200; key x; wait 200; click screen 1 70 13; wait 200; key o; wait 200; key Return; wait 200;"
          " click screen 1 70 312; wait 300; click screen 1 70 262; wait 200; shot xviewsplit.png; wait 3000; click Join; wait 300;"
          " click screen 1 70 13; wait 100; key Ctrl+A; key a; key b; key c; wait 100; key Return; wait 200; click Join;"
          " wait 200; shot xviewsplit-2.png", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "Split", XV_WIDTH, 420, XV_HEIGHT, 420, NULL);
  panel = xv_create (frame, SCROLLABLE_PANEL, NULL);
  xv_create (panel, SCROLLBAR, SCROLLBAR_DIRECTION, SCROLLBAR_VERTICAL, SCROLLBAR_SPLITTABLE, TRUE, NULL);
  name = xv_create (panel, PANEL_TEXT, PANEL_LABEL_STRING, "Name:", PANEL_VALUE_DISPLAY_LENGTH, 10,
                    PANEL_NOTIFY_PROC, text_proc, NULL);
  xv_create (panel, PANEL_CHECK_BOX, PANEL_LABEL_STRING, "Checks:", PANEL_CHOICE_STRINGS, "A", "B", NULL,
             PANEL_VALUE, 1, PANEL_NOTIFY_PROC, check_proc, NULL);
  xv_create (panel, PANEL_NUMERIC_TEXT, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Count:", PANEL_VALUE, 3,
             PANEL_VALUE_DISPLAY_LENGTH, 5, PANEL_NOTIFY_PROC, count_proc, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Join", PANEL_NOTIFY_PROC, join, NULL);
  list = xv_create (panel, PANEL_LIST, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "List:", PANEL_LIST_DISPLAY_ROWS, 4,
                    PANEL_LIST_WIDTH, 120, PANEL_LIST_STRINGS, "alpha", "beta", "gamma", "delta", "epsilon", "zeta", NULL,
                    PANEL_NOTIFY_PROC, list_proc, NULL);
  xv_set (panel, OPENWIN_SPLIT, OPENWIN_SPLIT_VIEW, xv_get (panel, OPENWIN_NTH_VIEW, 0),
          OPENWIN_SPLIT_DIRECTION, OPENWIN_SPLIT_HORIZONTAL, OPENWIN_SPLIT_POSITION, 210, NULL, NULL);
  notify_set_itimer_func (frame, (Notify_func) finish, ITIMER_REAL, &t, NULL);
  notify_set_itimer_func (panel, (Notify_func) change, ITIMER_REAL, &t2, NULL);
  xv_main_loop (frame);
  printf ("%s\n%s\n", log_, strcmp (log_, expect) ? "FAILED" : "ok");
  return !!strcmp (log_, expect);
}
