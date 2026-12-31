#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/svrimage.h>

/* XView scrolling lists as Qt list views
 * (src/xview_qt/libxview/panel/p_list.c): a click in Qt selects through
 * XView (the notify proc runs with the row), a row out of view scrolls in,
 * a non-exclusive list toggles, an inactive row refuses, a double-click
 * is reported (PANEL_LIST_DO_DBL_CLICK) and rows the program adds or
 * selects show in Qt. */
static Panel_item a, b;
static int sel_a = -1, notes_b, dbl;
static int note (Panel_item item, char *string, Xv_opaque client_data, Panel_list_op op, Event *event, int row)
{
  printf ("%s op %d row %d \"%s\"\n", item == a ? "a" : "b", (int) op, row, string);
  if (op == PANEL_LIST_OP_DBL_CLICK) dbl++;
  else if (item == a && op == PANEL_LIST_OP_SELECT) sel_a = row;
  else if (item == b) notes_b++;
  return XV_OK;
}
static Notify_value add_row (Notify_client c, int w)
{
  xv_set (b, PANEL_LIST_INSERT, 3, PANEL_LIST_STRING, 3, "added", PANEL_LIST_SELECT, 3, TRUE, NULL);
  return NOTIFY_DONE;
}
static Notify_value done (Notify_client c, int w)
{
  int ok = sel_a == 3 && dbl == 1 && notes_b == 2
           && xv_get (b, PANEL_LIST_SELECTED, 0) && !xv_get (b, PANEL_LIST_SELECTED, 1)
           && xv_get (b, PANEL_LIST_SELECTED, 2) && xv_get (b, PANEL_LIST_SELECTED, 3)
           && !strcmp ((char *) xv_get (b, PANEL_LIST_STRING, 3), "added");
  printf ("sel a %d (first %d) dbl %d notes b %d b0 %d b1 %d b2 %d b3 %d\n", sel_a, (int) xv_get (a, PANEL_LIST_FIRST_SELECTED),
          dbl, notes_b, (int) xv_get (b, PANEL_LIST_SELECTED, 0), (int) xv_get (b, PANEL_LIST_SELECTED, 1),
          (int) xv_get (b, PANEL_LIST_SELECTED, 2), (int) xv_get (b, PANEL_LIST_SELECTED, 3));
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
static unsigned short dot_bits[] = {
  0x0000, 0x07e0, 0x1ff8, 0x3ffc, 0x3ffc, 0x7ffe, 0x7ffe, 0x7ffe,
  0x7ffe, 0x7ffe, 0x7ffe, 0x3ffc, 0x3ffc, 0x1ff8, 0x07e0, 0x0000 };
int main (int argc, char **argv)
{
  char name[20];
  int i;
  alarm (25);
  /* row 17 is out of view at first; row 3 is double-clicked; b's row 1 is
   * inactive, row 0 toggled on, row 2 on */
  setenv ("MOTIFQT_SCRIPT", "wait 1000; click Fruit: row 17; wait 300; click Fruit: row 3 double; wait 300;"
          " click Flags: row 0; wait 300; click Flags: row 1; wait 300; click Flags: row 2; wait 1200; shot xviewlist.png", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  Frame frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "lists", XV_X, 0, XV_Y, 0, NULL);
  Panel panel = xv_create (frame, PANEL, NULL);
  Server_image dot = xv_create (XV_NULL, SERVER_IMAGE, XV_WIDTH, 16, XV_HEIGHT, 16, SERVER_IMAGE_DEPTH, 1,
                                SERVER_IMAGE_BITS, dot_bits, NULL);
  a = xv_create (panel, PANEL_LIST, PANEL_LABEL_STRING, "Fruit:", PANEL_LIST_DISPLAY_ROWS, 6,
                 PANEL_LIST_WIDTH, 120, PANEL_CHOOSE_ONE, TRUE, PANEL_LIST_DO_DBL_CLICK, TRUE,
                 PANEL_NOTIFY_PROC, note, NULL);
  for (i = 0; i < 20; i++) {
    sprintf (name, "fruit %d", i);
    xv_set (a, PANEL_LIST_INSERT, i, PANEL_LIST_STRING, i, name, NULL);
  }
  b = xv_create (panel, PANEL_LIST, PANEL_LABEL_STRING, "Flags:", PANEL_LIST_DISPLAY_ROWS, 4,
                 PANEL_LIST_WIDTH, 120, PANEL_CHOOSE_ONE, FALSE, PANEL_NOTIFY_PROC, note,
                 PANEL_LIST_STRINGS, "bold", "hidden", "red", NULL,
                 PANEL_LIST_GLYPH, 0, dot, PANEL_LIST_INACTIVE, 1, TRUE, NULL);
  window_fit (panel);
  window_fit (frame);
  static struct itimerval t1 = {{0,0},{3,200000}}, t2 = {{0,0},{4,200000}};
  notify_set_itimer_func ((Notify_client) &t1, add_row, ITIMER_REAL, &t1, NULL);
  notify_set_itimer_func ((Notify_client) &t2, done, ITIMER_REAL, &t2, NULL);
  xv_main_loop (frame);
  return 0;
}
