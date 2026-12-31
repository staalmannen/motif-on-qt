#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/textsw.h>

/* An XView text subwindow as a Qt plain text edit
 * (src/xview_qt/libxview/textsw/txt_qt.c): it takes the keyboard focus
 * XView gives the view, typing goes into the textsw (TEXTSW_CONTENTS reads
 * it), a textsw_replace and an insertion point the program sets show in
 * Qt (typing goes on from there), the focus XView moves to another textsw
 * follows, and a read-only textsw refuses typing (with XView's notice). */
static Textsw t, ro;
static char *contents (Textsw w)
{
  static char buf[256];
  int n = (int) xv_get (w, TEXTSW_LENGTH);
  if (n > 255) n = 255;
  xv_get (w, TEXTSW_CONTENTS, 0, buf, n);
  buf[n] = 0;
  return buf;
}
static Notify_value replace_a (Notify_client c, int w) { textsw_replace (t, 0, 1, "Z", 1); return NOTIFY_DONE; }
static Notify_value to_start (Notify_client c, int w) { xv_set (t, TEXTSW_INSERTION_POINT, 0, NULL); return NOTIFY_DONE; }
static Notify_value focus_ro (Notify_client c, int w) { xv_set (textsw_first (ro), WIN_SET_FOCUS, NULL); return NOTIFY_DONE; }
static Notify_value done (Notify_client c, int w)
{
  char a[256];
  int ok;
  strcpy (a, contents (t));
  ok = !strcmp (a, "<Zbc\ndefxy!") && !strcmp (contents (ro), "ro");
  printf ("t \"%s\" ro \"%s\"\n", a, contents (ro));
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  alarm (25);
  /* t has the focus at start; the program gives it to ro later */
  setenv ("MOTIFQT_SCRIPT", "wait 1000; key Ctrl+End; key x; key y; wait 900; key !; wait 900; key <;"
          " wait 900; key q; wait 600; shot xviewtextsw.png; dialog", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  Frame frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "textsw", XV_X, 0, XV_Y, 0, NULL);
  t = xv_create (frame, TEXTSW, WIN_ROWS, 5, WIN_COLUMNS, 30, TEXTSW_CONTENTS, "abc\ndef", NULL);
  ro = xv_create (frame, TEXTSW, WIN_BELOW, t, XV_X, 0, WIN_ROWS, 3, WIN_COLUMNS, 30, TEXTSW_CONTENTS, "ro",
                  TEXTSW_READ_ONLY, TRUE, NULL);
  window_fit (frame);
  static struct itimerval t1 = {{0,0},{1,500000}}, t2 = {{0,0},{2,400000}}, t4 = {{0,0},{3,300000}}, t3 = {{0,0},{5,500000}};
  notify_set_itimer_func ((Notify_client) &t1, replace_a, ITIMER_REAL, &t1, NULL);
  notify_set_itimer_func ((Notify_client) &t2, to_start, ITIMER_REAL, &t2, NULL);
  notify_set_itimer_func ((Notify_client) &t4, focus_ro, ITIMER_REAL, &t4, NULL);
  notify_set_itimer_func ((Notify_client) &t3, done, ITIMER_REAL, &t3, NULL);
  xv_main_loop (frame);
  return 0;
}
