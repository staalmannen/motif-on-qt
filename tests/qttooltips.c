/* Qt's tooltips for toolkits on our Xlib (include/mq_tooltips.h) */
#include <X11/Xlib.h>
#include <mq_tooltips.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(e) do { if (!(e)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); exit (1); } } while (0)

static void pump (Display *dpy, int ms)
{
  for (int i = 0; i < ms / 10; i++) {
    while (XPending (dpy)) { XEvent e; XNextEvent (dpy, &e); }
    struct timespec ts = { 0, 10 * 1000000 };
    nanosleep (&ts, NULL);
  }
}

int main (void)
{
  Display *dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  Window w = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 0, 0, 300, 200, 0, 0, 0xffffff);
  XMapWindow (dpy, w);
  pump (dpy, 300);
  CHECK (mq_tooltip_text () == NULL);
  mq_tooltip_show (dpy, 50, 50, "Save <the> file\n& more");
  pump (dpy, 300);
  char *t = mq_tooltip_text ();
  printf ("tooltip \"%s\"\n", t ? t : "(none)");
  CHECK (t && !strcmp (t, "Save <the> file\n& more"));
  free (t);
  mq_tooltip_hide ();
  pump (dpy, 500);
  CHECK (mq_tooltip_text () == NULL);
  printf ("ok\n");
  return 0;
}
