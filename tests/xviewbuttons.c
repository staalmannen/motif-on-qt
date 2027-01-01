/* XView regression test: panel buttons and choices are Qt buttons, check
 * boxes, radio buttons and combo boxes; XView's notify procs, values,
 * menus and item changes work as with its own drawing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/svrimage.h>

static Frame frame;
static Panel_item hidden_item, inactive_item, size_item;
static char log_[1000];

static void note (const char *s, int v)
{
  sprintf (log_ + strlen (log_), "%s=%d ", s, v);
}
static void button (Panel_item item, Event *event)
{
  char *s = (char *) xv_get (item, PANEL_LABEL_STRING);
  note (s ? s : "image", event != NULL);
}
static void once (Panel_item item, Event *event)
{
  note ("Once", 1);
  xv_destroy_safe (item);
}
static void choice (Panel_item item, int value, Event *event)
{
  note ((char *) xv_get (item, XV_KEY_DATA, 1), value);
  if ((int) xv_get (item, PANEL_VALUE) != value) note ("WRONG", (int) xv_get (item, PANEL_VALUE));
}
static void menu_pick (Menu menu, Menu_item item)
{
  note ((char *) xv_get (item, MENU_STRING), 1);
}
/* the program changes things: Qt must follow (the next clicks tell) */
static void change (Panel_item item, Event *event)
{
  note ("Change", 1);
  xv_set (size_item, PANEL_VALUE, 0, NULL);
  xv_set (inactive_item, PANEL_INACTIVE, FALSE, NULL);
  xv_set (hidden_item, XV_SHOW, FALSE, NULL);
}
static Notify_value finish (Notify_client c, int which)
{
  xv_destroy_safe (frame);
  return NOTIFY_DONE;
}

#define ACT(name) PANEL_NOTIFY_PROC, choice, XV_KEY_DATA, 1, name

int main (int argc, char **argv)
{
  static unsigned short bits[16] = { 0xffff, 0x8001, 0xbffd, 0xa005, 0xa005, 0xa005, 0xa005, 0xa005,
                                     0xa005, 0xa005, 0xa005, 0xa005, 0xa005, 0xbffd, 0x8001, 0xffff };
  const char *expect = "Push=1 Once=1 Save=1 Color=2 Opts=5 Check=3 Radio=1 Size=2 Small=1 "
                       "Change=1 Off=1 ";
  struct itimerval t = { { 0, 0 }, { 7, 0 } };
  Panel panel;
  Menu menu;
  Server_image image;
  alarm (25);
  setenv ("MOTIFQT_SCRIPT",
          "wait 1000; shot xviewbuttons.png; click Push; wait 150; click Once; wait 150; click Off; wait 150;"
          " click File 3; wait 400; shot xviewbuttons-menu.png; key Down; wait 100; key Down; wait 100; key Return; wait 300; click Blue; wait 150;"
          " click OptC; wait 150; click CheckB; wait 150; click RadioB; wait 150; click Size: row 2; wait 200;"
          " click Small: row 1; wait 200; click Change; wait 200; click Off; wait 150; click Hidden; wait 200;"
          " shot xviewbuttons-2.png", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "Buttons", NULL);
  panel = xv_create (frame, PANEL, NULL);
  image = xv_create (XV_NULL, SERVER_IMAGE, XV_WIDTH, 16, XV_HEIGHT, 16, SERVER_IMAGE_BITS, bits, NULL);
  menu = xv_create (XV_NULL, MENU, MENU_NOTIFY_PROC, menu_pick, MENU_STRINGS, "Open", "Save", NULL, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Push", PANEL_NOTIFY_PROC, button, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "File", PANEL_ITEM_MENU, menu, NULL);
  inactive_item = xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Off", PANEL_INACTIVE, TRUE,
                             PANEL_NOTIFY_PROC, button, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_IMAGE, image, PANEL_NOTIFY_PROC, button, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Once", PANEL_NOTIFY_PROC, once, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Change", PANEL_NOTIFY_PROC, change, NULL);
  hidden_item = xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Hidden", PANEL_NOTIFY_PROC, button, NULL);
  xv_create (panel, PANEL_CHOICE, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Color:", ACT ("Color"),
             PANEL_CHOICE_STRINGS, "Red", "Green", "Blue", NULL, NULL);
  xv_create (panel, PANEL_TOGGLE, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Options:", ACT ("Opts"),
             PANEL_CHOICE_STRINGS, "OptA", "OptB", "OptC", NULL, PANEL_VALUE, 1, NULL);
  xv_create (panel, PANEL_CHECK_BOX, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Checks:", ACT ("Check"),
             PANEL_CHOICE_STRINGS, "CheckA", "CheckB", NULL, PANEL_VALUE, 1, NULL);
  xv_create (panel, PANEL_CHOICE, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Radios:", ACT ("Radio"),
             PANEL_FEEDBACK, PANEL_MARKED, PANEL_CHOICE_STRINGS, "RadioA", "RadioB", NULL, NULL);
  size_item = xv_create (panel, PANEL_CHOICE_STACK, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Size:", ACT ("Size"),
             PANEL_CHOICE_STRINGS, "Small", "Medium", "Extra large", NULL, NULL);
  xv_create (panel, PANEL_CHOICE, PANEL_LABEL_STRING, "Small:", ACT ("Small"), PANEL_DISPLAY_LEVEL, PANEL_NONE,
             PANEL_CHOICE_STRINGS, "One", "Two", NULL, NULL);
  window_fit (panel);
  window_fit (frame);
  notify_set_itimer_func (frame, (Notify_func) finish, ITIMER_REAL, &t, NULL);
  xv_main_loop (frame);
  printf ("%s\n%s\n", log_, strcmp (log_, expect) ? "FAILED" : "ok");
  return !!strcmp (log_, expect);
}
