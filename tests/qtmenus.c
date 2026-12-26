/* Qt's popup menus for toolkits on our Xlib (include/mq_menus.h),
 * answered by the test script's "popup" step */
#include <X11/Xlib.h>
#include <mq_menus.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); exit (1); } } while (0)

static MqMenu *build (void)
{
  MqMenu *m = mq_menu_new ();
  mq_menu_add_title (m, "Edit");
  mq_menu_add_item (m, "&Undo", "Ctrl+Z", MQ_MENU_DISABLED, 1);
  mq_menu_add_item (m, "Cu&t", "Ctrl+X", 0, 2);
  mq_menu_add_separator (m);
  mq_menu_add_item (m, "Wrap", NULL, MQ_MENU_CHECK | MQ_MENU_CHECKED, 3);
  mq_menu_add_item (m, "Left", NULL, MQ_MENU_RADIO | MQ_MENU_CHECKED, 4);
  mq_menu_add_item (m, "Right", NULL, MQ_MENU_RADIO, 5);
  MqMenu *sub = mq_menu_add_submenu (m, "&Insert", 0);
  mq_menu_add_item (sub, "Date", NULL, 0, 10);
  unsigned int px[16 * 16];
  for (int i = 0; i < 256; i++) px[i] = 0xffcc2020u;
  mq_menu_set_icon (m, 10, px, 16, 16);
  return m;
}

int main (void)
{
  setvbuf (stdout, NULL, _IONBF, 0);
  Display *dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  Window w = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 0, 0, 300, 200, 0, 0, 0xffffff);
  XMapWindow (dpy, w);
  XFlush (dpy);

  MqMenu *m = build ();
  CHECK (mq_menu_popup (dpy, m, 50, 50, 0, -1, NULL, 0, -1) == 2);          /* popup Cut */
  CHECK (mq_menu_popup (dpy, m, 50, 50, 0, -1, NULL, 0, -1) == 10);         /* popup Insert/Date */
  CHECK (mq_menu_popup (dpy, m, 50, 50, 150, 5, NULL, 0, -1) == MQ_MENU_NONE); /* popup (closed) */
  CHECK (mq_menu_popup (dpy, m, 50, 50, 0, -1, NULL, 0, -1) == MQ_MENU_LEFT);  /* key Left */
  mq_menu_free (m);

  /* a menu bar's other title under the pointer */
  MqMenuZone z[2] = { { 0, 0, 40, 20 }, { 40, 0, 40, 20 } };
  m = build ();
  int r = mq_menu_popup (dpy, m, 0, 20, 0, -1, z, 2, 0);
  printf ("zone result %d\n", r);
  CHECK (MQ_MENU_IS_ZONE (r) && MQ_MENU_ZONE_INDEX (r) == 1);
  mq_menu_free (m);
  printf ("ok\n");
  return 0;
}
