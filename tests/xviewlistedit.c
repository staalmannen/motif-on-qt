#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/panel.h>

/* An XView scrolling list in edit mode stays a Qt list view while a row
 * is edited in place (src/xview_qt/libxview/panel/p_list.c): the list's
 * "Change", for the row clicked, puts its text item (a Qt line edit) over
 * Qt's row, which shows empty under it; what is typed, ended with Return,
 * becomes the row through XView (the notify proc validates it). */
static Frame frame;
static Panel_item list;
static int validated = -1;
static int note (Panel_item item, char *string, Xv_opaque client_data, Panel_list_op op, Event *event, int row)
{
  printf ("op %d row %d \"%s\"\n", (int) op, row, string ? string : "");
  if (op == PANEL_LIST_OP_VALIDATE) validated = row;
  return XV_OK;
}
static Notify_value change (Notify_client c, int w)
{
  Menu m = (Menu) xv_get (list, PANEL_ITEM_MENU);
  int n = (int) xv_get (m, MENU_NITEMS);
  for (int i = 1; i <= n; i++) {
    Menu_item mi = (Menu_item) xv_get (m, MENU_NTH_ITEM, i);
    char *s = (char *) xv_get (mi, MENU_STRING);
    if (s && !strcmp (s, "Change")) {
      void (*proc) (Menu, Menu_item) = (void (*) (Menu, Menu_item)) xv_get (mi, MENU_ACTION_PROC);
      if (proc) proc (m, mi);
    }
  }
  return NOTIFY_DONE;
}
static Notify_value done (Notify_client c, int w)
{
  char *s = (char *) xv_get (list, PANEL_LIST_STRING, 1);
  int ok = s && !strcmp (s, "xy") && validated == 1;
  printf ("row 1 \"%s\"  validated %d\n", s ? s : "", validated);
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  if (!getenv ("MOTIFQT_SCRIPT"))
    setenv ("MOTIFQT_SCRIPT", "wait 1000; click Items: row 1; wait 2500; key ctrl+a; wait 50; key X; wait 50; key Y; wait 300; key Return", 0);
  alarm (25);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "edit", XV_WIDTH, 300, XV_HEIGHT, 220, NULL);
  Panel panel = xv_create (frame, PANEL, NULL);
  list = xv_create (panel, PANEL_LIST, PANEL_LABEL_STRING, "Items:", PANEL_LIST_DISPLAY_ROWS, 5, PANEL_LIST_WIDTH, 200,
                    PANEL_LIST_STRINGS, "First", "Second", "Third", "Fourth", NULL,
                    PANEL_NOTIFY_PROC, note, NULL);
  xv_set (list, PANEL_LIST_MODE, PANEL_LIST_EDIT, NULL);
  static struct itimerval t1 = {{0,0},{1,600000}}, t2 = {{0,0},{6,0}};
  notify_set_itimer_func ((Notify_client) &t1, change, ITIMER_REAL, &t1, NULL);
  notify_set_itimer_func ((Notify_client) &t2, done, ITIMER_REAL, &t2, NULL);
  xv_main_loop (frame);
  return 0;
}
