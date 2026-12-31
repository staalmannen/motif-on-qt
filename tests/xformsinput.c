/* XForms' input objects as Qt line edits (multi-line: plain text edits) (src/xforms_qt/input.c):
 * what is typed reaches the object's string and callback, Tab moves XForms'
 * focus, FL_INT_INPUT takes digits only, a program's validator can refuse a
 * change, and strings the program sets show in the Qt field;
 * a multi-line input takes new lines. */
#include <forms.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FL_OBJECT *a, *b, *s, *v, *m;
static int calls_a, calls_b, fails;

#define CHECK(c) do { if (!(c)) { printf ("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void cb (FL_OBJECT *o, long d)
{
  (void) d;
  if (o == a) calls_a++;
  if (o == b) calls_b++;
}

/* refuses an 'x' */
static int no_x (FL_OBJECT *o, const char *old, const char *cur, int c)
{
  (void) o; (void) old; (void) c;
  return strchr (cur, 'x') ? FL_INVALID : FL_VALID;
}

static void later (int id, void *x)
{
  (void) id; (void) x;
  fl_set_input (s, "set");
}

static void done (int id, void *x)
{
  (void) id; (void) x;
  printf ("a \"%s\" (%d calls)  b \"%s\" (%d calls)  s \"%s\"  v \"%s\"\n",
          fl_get_input (a), calls_a, fl_get_input (b), calls_b,
          fl_get_input (s), fl_get_input (v));
  CHECK (!strcmp (fl_get_input (a), "hi"));
  CHECK (calls_a == 2);                     /* FL_RETURN_CHANGED: each key */
  CHECK (!strcmp (fl_get_input (b), "42")); /* the 'z' is refused */
  CHECK (calls_b == 2);
  CHECK (!strcmp (fl_get_input (s), "setq"));
  CHECK (!strcmp (fl_get_input (v), "ab"));
  printf ("m \"%s\"\n", fl_get_input (m));
  CHECK (!strcmp (fl_get_input (m), "one\nz"));   /* Return types a new line */
  printf (fails ? "FAILED\n" : "ok\n");
  exit (fails != 0);
}

int main (int argc, char **argv)
{
  setenv ("MOTIFQT_SCRIPT", "wait 600; key h; wait 50; key i; wait 100; key Tab; wait 100;"
          " key 4; key z; key 2; wait 100; key Tab; wait 100; key q; wait 100; key Tab;"
          " wait 100; key a; key x; key b; wait 100; key Tab; wait 100; key Return; key z", 0);
  fl_initialize (&argc, argv, "xformsinput", 0, 0);
  FL_FORM *f = fl_bgn_form (FL_UP_BOX, 320, 260);
  a = fl_add_input (FL_NORMAL_INPUT, 80, 10, 200, 28, "Name");
  fl_set_object_callback (a, cb, 0);
  fl_set_input_return (a, FL_RETURN_CHANGED);
  b = fl_add_input (FL_INT_INPUT, 80, 45, 200, 28, "Count");
  fl_set_object_callback (b, cb, 0);
  fl_set_input_return (b, FL_RETURN_CHANGED);
  s = fl_add_input (FL_SECRET_INPUT, 80, 80, 200, 28, "Secret");
  v = fl_add_input (FL_NORMAL_INPUT, 80, 115, 200, 28, "No x");
  fl_set_input_filter (v, no_x);
  m = fl_add_input (FL_MULTILINE_INPUT, 80, 150, 200, 90, "Notes");
  fl_set_input (m, "one");
  fl_end_form ();
  fl_show_form (f, FL_PLACE_CENTER, FL_FULLBORDER, "xformsinput");
  fl_add_timeout (300, later, 0);
  fl_add_timeout (2500, done, 0);
  fl_do_forms ();
  return 0;
}
