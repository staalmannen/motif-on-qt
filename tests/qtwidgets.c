/* Qt widgets in a toolkit's X windows (include/mq_widgets.h) */
#include <X11/Xlib.h>
#include <mq_widgets.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(e) do { if (!(e)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); exit (1); } } while (0)

static int notified;
static void notify_cb (MqLineEdit *e, int what, void *data)
{
  (void) e;
  if (what == MQ_EDIT_CHANGED) (*(int *) data)++;
}

static int changed, focus_in, focus_out, x_focus_out, tab_keys, return_keys;

static void pump (Display *dpy, int ms, MqLineEdit *ed)
{
  Atom msg = mq_widget_message_atom (dpy);
  for (int i = 0; i < ms / 10; i++) {
    while (XPending (dpy)) {
      XEvent e;
      XNextEvent (dpy, &e);
      if (e.type == ClientMessage && e.xclient.message_type == msg && e.xclient.data.l[0] == mq_line_edit_id (ed)) {
        if (e.xclient.data.l[1] == MQ_EDIT_CHANGED) changed++;
        if (e.xclient.data.l[1] == MQ_EDIT_FOCUS_IN) focus_in++;
        if (e.xclient.data.l[1] == MQ_EDIT_FOCUS_OUT) focus_out++;
      } else if (e.type == FocusOut) {
        x_focus_out++;
      } else if (e.type == KeyPress) {
        KeySym k = XLookupKeysym (&e.xkey, 0);
        if (k == 0xff09 || k == 0xfe20) tab_keys++;
        if (k == 0xff0d) return_keys++;
      }
    }
    struct timespec ts = { 0, 10 * 1000000 };
    nanosleep (&ts, NULL);
  }
}

int main (void)
{
  /* the script types into whatever has the focus: the field, once focused */
  setenv ("MOTIFQT_SCRIPT", "wait 600; key a; key b; key Tab; key Return; wait 1200; key c; wait 900; key Return; key y; key Tab; wait 100; key Shift+Tab", 1);
  Display *dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  Window w = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 0, 0, 300, 200, 0, 0, 0xffffff);
  XSelectInput (dpy, w, KeyPressMask | FocusChangeMask | ExposureMask);
  XMapWindow (dpy, w);
  MqLineEdit *ed = mq_line_edit_new (dpy, w);
  CHECK (ed);
  CHECK (mq_line_edit_parent (ed) == w);
  mq_line_edit_set_geometry (ed, 10, 10, 200, 30);
  mq_line_edit_set_visible (ed, 1);
  pump (dpy, 200, ed);

  /* text: UTF-8 in and out; setting it is no change by the user */
  mq_line_edit_set_text (ed, "h\xc3\xa9llo");
  char *t = mq_line_edit_text (ed);
  CHECK (!strcmp (t, "h\xc3\xa9llo"));
  free (t);
  /* positions are UTF-8 bytes: after "hé" is 3 */
  mq_line_edit_set_selection (ed, 3, 0);
  int c, a;
  mq_line_edit_selection (ed, &c, &a);
  printf ("selection %d %d\n", c, a);
  CHECK (c == 3 && a == 0);
  mq_line_edit_set_selection (ed, 1, 6);
  mq_line_edit_selection (ed, &c, &a);
  CHECK (c == 1 && a == 6);
  mq_line_edit_set_selection (ed, 6, 6);

  /* the program gives it the focus: no notification, and the X window
   * keeps the focus */
  mq_line_edit_focus (ed);
  pump (dpy, 100, ed);
  CHECK (mq_line_edit_has_focus (ed));
  CHECK (focus_in == 0);
  int before = x_focus_out;

  /* the user types: a and b change it, Tab and Return go on to the window */
  pump (dpy, 1200, ed);
  t = mq_line_edit_text (ed);
  printf ("typed \"%s\" changed %d tab %d return %d focus-out %d\n", t, changed, tab_keys, return_keys, x_focus_out - before);
  CHECK (!strcmp (t, "h\xc3\xa9lloab"));
  free (t);
  CHECK (changed == 2);
  CHECK (tab_keys >= 1 && return_keys >= 1);
  CHECK (x_focus_out == before);

  /* a callback instead of ClientMessages: the next key goes to a second
   * field that notifies that way */
  MqLineEdit *ed2 = mq_line_edit_new (dpy, w);
  mq_line_edit_set_geometry (ed2, 10, 50, 200, 30);
  mq_line_edit_set_visible (ed2, 1);
  mq_line_edit_set_notify (ed2, notify_cb, &notified);
  mq_line_edit_focus (ed2);
  int changed_before = changed;
  pump (dpy, 900, ed);
  t = mq_line_edit_text (ed2);
  printf ("second field \"%s\" notified %d\n", t, notified);
  CHECK (!strcmp (t, "c") && notified == 1 && changed == changed_before);
  free (t);
  mq_line_edit_destroy (ed2);

  /* a multi-line field: Return types a new line, Tab a tab (with
   * MQ_EDIT_TABS), Shift+Tab goes on to the window */
  MqLineEdit *ed3 = mq_text_edit_new (dpy, w);
  CHECK (ed3);
  mq_line_edit_set_geometry (ed3, 10, 90, 200, 80);
  mq_line_edit_set_flags (ed3, MQ_EDIT_TABS);
  mq_line_edit_set_visible (ed3, 1);
  mq_line_edit_set_text (ed3, "one\ntw\xc3\xb6");
  mq_line_edit_set_selection (ed3, 8, 4);
  mq_line_edit_selection (ed3, &c, &a);
  CHECK (c == 8 && a == 4);
  mq_line_edit_set_selection (ed3, 8, 8);
  notified = 0;
  mq_line_edit_set_notify (ed3, notify_cb, &notified);
  mq_line_edit_focus (ed3);
  int tabs_before = tab_keys;
  pump (dpy, 1200, ed);
  t = mq_line_edit_text (ed3);
  printf ("multi-line \"%s\" notified %d shift-tab %d\n", t, notified, tab_keys - tabs_before);
  CHECK (!strcmp (t, "one\ntw\xc3\xb6\ny\t"));
  CHECK (notified == 3);
  CHECK (tab_keys - tabs_before == 1);
  free (t);
  mq_line_edit_destroy (ed3);

  /* validators */
  mq_line_edit_set_flags (ed, MQ_EDIT_INTEGER);
  mq_line_edit_set_text (ed, "");
  mq_line_edit_unfocus (ed);
  CHECK (!mq_line_edit_has_focus (ed));
  CHECK (x_focus_out == before);
  mq_line_edit_destroy (ed);
  pump (dpy, 100, NULL);
  printf ("ok\n");
  return 0;
}
