/*
 * mq_file_dialog (include/mq_dialogs.h), the Qt file dialog toolkits on
 * our Xlib (FOX, FLTK) use: answered by the test script's "file" step
 * (examples/CMakeLists.txt). argv[1], or $QTDIALOGS_DIR, is a directory
 * holding a.txt and b.txt.
 */
#include <X11/Xlib.h>
#include <mq_dialogs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit (1); } } while (0)

static int count (const char *p) { int n = 0; for (; *p; p += strlen (p) + 1) n++; return n; }

int main (int argc, char **argv)
{
  char want[4096];
  if (argc < 2 && !getenv ("QTDIALOGS_DIR")) return 2;
  const char *dir = argc > 1 ? argv[1] : getenv ("QTDIALOGS_DIR");
  Display *dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  Window w = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 0, 0, 100, 100, 0, 0, 0);
  XMapWindow (dpy, w);
  XSync (dpy, False);
  CHECK (mq_use_qt_dialogs ());

  /* open, starting at a file; the second filter chosen at start stays */
  int filter = 1;
  snprintf (want, sizeof want, "%s/b.txt", dir);
  char *r = mq_file_dialog (dpy, w, MQ_FILE_OPEN, "Open", want, "Text (*.txt);;All (*)", &filter);
  CHECK (r && count (r) == 1 && !strcmp (r, want) && filter == 1);
  free (r);

  /* several */
  r = mq_file_dialog (dpy, w, MQ_FILE_OPEN_MANY, "Open several", dir, NULL, NULL);
  CHECK (r && count (r) == 2);
  free (r);

  /* save, a new name */
  r = mq_file_dialog (dpy, w, MQ_FILE_SAVE, "Save", dir, NULL, NULL);
  snprintf (want, sizeof want, "%s/new.dat", dir);
  CHECK (r && !strcmp (r, want));
  free (r);

  /* existing or new, with our button text */
  mq_file_dialog_accept_label ("Use File");
  r = mq_file_dialog (dpy, w, MQ_FILE_ANY, "Any", dir, NULL, NULL);
  snprintf (want, sizeof want, "%s/other.dat", dir);
  CHECK (r && !strcmp (r, want));
  free (r);

  /* cancelled */
  CHECK (!mq_file_dialog (dpy, w, MQ_FILE_OPEN, "Cancel", dir, NULL, NULL));
  /* a message box: the button pressed, by its index; escaped */
  const char *buttons[] = { "&Cancel", "Do&n't Save", "&Save" };
  CHECK (mq_message_box (dpy, w, MQ_MESSAGE_QUESTION, "Save?", "Save changes?", buttons, 3, 2) == 1);
  CHECK (mq_message_box (dpy, w, MQ_MESSAGE_WARNING, "Save?", "Save changes?", buttons, 3, 2) == -1);

  /* input */
  r = mq_input_dialog (dpy, w, "Name", "Your name:", "x", 0);
  CHECK (r && !strcmp (r, "Ada Lovelace"));
  free (r);
  CHECK (!mq_input_dialog (dpy, w, "Secret", "Password:", "", MQ_INPUT_PASSWORD));

  /* colour */
  unsigned char rgba[4] = { 1, 2, 3, 255 };
  CHECK (mq_color_dialog (dpy, w, "Colour", rgba, 0));
  CHECK (rgba[0] == 0x12 && rgba[1] == 0x34 && rgba[2] == 0x56 && rgba[3] == 255);

  /* font */
  MqFontChoice f = { "Sans", 100, 400, 0, 0 };
  CHECK (mq_font_dialog (dpy, w, "Font", &f));
  printf ("font: %s %d %d %d\n", f.family, f.points_x10, f.weight, f.italic);
  CHECK (!strcmp (f.family, "DejaVu Sans Mono") && f.points_x10 == 140 && f.weight == 700 && f.italic != 0);

  XCloseDisplay (dpy);
  printf ("ok\n");
  return 0;
}
