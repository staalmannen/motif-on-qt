#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/openmenu.h>

/* XView menus as Qt menus (src/xview_qt/libxview/menu/om_public.c):
 * menu_show runs a Qt menu; the chosen item's notify proc runs (an item's
 * own, or the menu's), a pullright's item reaches its submenu's notify, a
 * toggle menu's item flips (MENU_SELECTED), the done proc runs, and a
 * dismissed menu notifies nothing. Shown from timers, answered by the
 * script's "popup". */
static Panel panel;
static Menu edit, flags;
static Menu_item bold;
static int copied, deep, flag_notes, dones;
static void copy_proc (Menu m, Menu_item mi) { copied++; }
static void deep_proc (Menu m, Menu_item mi) { printf ("deep \"%s\"\n", (char *) xv_get (mi, MENU_STRING)); deep++; }
static void flag_proc (Menu m, Menu_item mi) { flag_notes++; }
static void done_proc (Menu m, Xv_opaque result) { dones++; }
static void show (Menu m)
{
  Event ev;
  memset (&ev, 0, sizeof ev);
  event_set_id (&ev, MS_RIGHT);
  event_set_x (&ev, 20);
  event_set_y (&ev, 20);
  menu_show (m, panel, &ev, NULL);
}
static Notify_value show1 (Notify_client c, int w) { show (edit); return NOTIFY_DONE; }
static Notify_value show2 (Notify_client c, int w) { show (edit); return NOTIFY_DONE; }
static Notify_value show3 (Notify_client c, int w) { show (flags); return NOTIFY_DONE; }
static Notify_value show4 (Notify_client c, int w) { show (edit); return NOTIFY_DONE; }
static Notify_value done (Notify_client c, int w)
{
  int ok = copied == 1 && deep == 1 && flag_notes == 1 && xv_get (bold, MENU_SELECTED) && dones == 4;
  printf ("copied %d deep %d flag notes %d bold %d dones %d\n", copied, deep, flag_notes, (int) xv_get (bold, MENU_SELECTED), dones);
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  alarm (25);
  setenv ("MOTIFQT_SCRIPT", "wait 1300; popup Copy; wait 800; popup More/Deep; wait 800; popup Bold; wait 800; popup", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  Frame frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "menus", XV_X, 0, XV_Y, 0, XV_WIDTH, 200, XV_HEIGHT, 100, NULL);
  panel = xv_create (frame, PANEL, NULL);
  Menu more = xv_create (XV_NULL, MENU, MENU_STRINGS, "Shallow", "Deep", NULL, MENU_NOTIFY_PROC, deep_proc, NULL);
  edit = xv_create (XV_NULL, MENU, MENU_TITLE_ITEM, "Edit", MENU_DONE_PROC, done_proc,
                    MENU_ITEM, MENU_STRING, "Cut", MENU_INACTIVE, TRUE, NULL,
                    MENU_ITEM, MENU_STRING, "Copy", MENU_NOTIFY_PROC, copy_proc, NULL,
                    MENU_PULLRIGHT_ITEM, "More", more, NULL);
  flags = xv_create (XV_NULL, MENU_TOGGLE_MENU, MENU_STRINGS, "Italic", "Bold", NULL,
                     MENU_NOTIFY_PROC, flag_proc, MENU_DONE_PROC, done_proc, NULL);
  bold = (Menu_item) xv_get (flags, MENU_NTH_ITEM, 2);
  static struct itimerval t1 = {{0,0},{1,0}}, t2 = {{0,0},{1,800000}}, t3 = {{0,0},{2,600000}},
                          t4 = {{0,0},{3,400000}}, t5 = {{0,0},{4,600000}};
  notify_set_itimer_func ((Notify_client) &t1, show1, ITIMER_REAL, &t1, NULL);
  notify_set_itimer_func ((Notify_client) &t2, show2, ITIMER_REAL, &t2, NULL);
  notify_set_itimer_func ((Notify_client) &t3, show3, ITIMER_REAL, &t3, NULL);
  notify_set_itimer_func ((Notify_client) &t4, show4, ITIMER_REAL, &t4, NULL);
  notify_set_itimer_func ((Notify_client) &t5, done, ITIMER_REAL, &t5, NULL);
  xv_main_loop (frame);
  return 0;
}
