/* XForms regression test: buttons, check marks, light buttons, sliders and
 * progress bars are Qt widgets (src/xforms_qt/xfq_btn.c) while XForms
 * decides what a click does: toggles, radio groups, touch and return
 * buttons, shortcuts, a slider's value; objects hidden, freed by their own
 * callback, relabelled, or with another object on top of them. */
#include <forms.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char seen[1024];
static FL_FORM *form;
static FL_OBJECT *slider, *bar, *gone, *hidden, *late, *input, *push;

static void add (const char *s) { strncat (seen, s, sizeof seen - strlen (seen) - 1); }

static void cb (FL_OBJECT *ob, long arg)
{
  char buf[80];
  if (arg == 2) snprintf (buf, sizeof buf, "%s=%d ", ob->label, fl_get_button (ob));
  else snprintf (buf, sizeof buf, "%.3s ", ob->label);   /* ^K underlines the K: "K\be" */
  add (buf);
}

static void slide (FL_OBJECT *ob, long arg)
{
  (void) arg;
  fl_set_slider_value (bar, fl_get_slider_value (ob));
  fl_set_object_label (bar, "moved");
}

static void change (FL_OBJECT *ob, long arg)
{
  (void) ob; (void) arg;
  add ("change ");
  fl_hide_object (hidden);
  fl_set_button (push, 0);
  fl_set_object_label (late, "New & old");
  fl_activate_object (late);
}

static void free_me (FL_OBJECT *ob, long arg)
{
  (void) arg;
  add ("free ");
  fl_delete_object (ob);
  fl_free_object (ob);
}

static FL_OBJECT *button (int type, int x, int y, const char *label, long arg)
{
  FL_OBJECT *ob = fl_add_button (type, x, y, 90, 26, label);
  fl_set_object_callback (ob, cb, arg);
  return ob;
}

static void done (int id, void *data)
{
  const char *want = "Pla Push=1 One=1 Two=1 Chk=1 Rnd=1 Lit=1 Lit=0 K\be change New free Und ";
  char buf[200];
  double v = fl_get_slider_value (slider);
  int ok;
  (void) id; (void) data;
  snprintf (buf, sizeof buf, "input '%s' slider %.2f", fl_get_input (input), v);
  ok = !strcmp (seen, want) && !strcmp (fl_get_input (input), "abc") && v > 0.6 && v < 0.9;
  printf ("%s\n%s\n%s\n", seen, buf, ok ? "ok" : "FAILED");
  fflush (stdout);
  _exit (!ok);
}

int main (int argc, char **argv)
{
  FL_OBJECT *ob;
  alarm (25);
  setenv ("MOTIFQT_SCRIPT",
          "wait 500; click screen 1 200 200; key a; click Plain; wait 100; key b; click Push; wait 100; click One; wait 100;"
          " click Two; wait 100; click Chk; wait 100; click Rnd; wait 100; click Lit; wait 100; click Lit; wait 100;"
          " shot xformsbuttons.png; click Key; wait 100; click Change; wait 300;"
          " shot xformsbuttons-2.png; click screen 1 245 62; wait 100; click screen 1 245 92; wait 100;"
          " click Free; wait 200; click Under; wait 100; key c; wait 100;"
          " drag slider 100 12 150 12; wait 300; shot xformsbuttons-3.png", 0);
  fl_initialize (&argc, argv, "XformsButtons", 0, 0);
  form = fl_bgn_form (FL_UP_BOX, 320, 340);
  button (FL_NORMAL_BUTTON, 10, 10, "Plain", 1);
  push = button (FL_PUSH_BUTTON, 110, 10, "Push", 2);
  fl_bgn_group ();
  ob = button (FL_RADIO_BUTTON, 10, 50, "One", 2);
  ob = button (FL_RADIO_BUTTON, 110, 50, "Two", 2);
  fl_end_group ();
  ob = fl_add_checkbutton (FL_PUSH_BUTTON, 10, 85, 70, 26, "Chk"); fl_set_object_callback (ob, cb, 2);
  ob = fl_add_roundbutton (FL_PUSH_BUTTON, 80, 85, 70, 26, "Rnd"); fl_set_object_callback (ob, cb, 2);
  ob = fl_add_lightbutton (FL_PUSH_BUTTON, 150, 85, 55, 26, "Lit"); fl_set_object_callback (ob, cb, 2);
  ob = button (FL_NORMAL_BUTTON, 210, 10, "Key", 1);
  fl_set_object_shortcut (ob, "^K", 1);
  hidden = button (FL_NORMAL_BUTTON, 210, 50, "Hidden", 1);
  late = button (FL_NORMAL_BUTTON, 210, 80, "Late", 1);
  fl_deactivate_object (late);
  ob = button (FL_RETURN_BUTTON, 10, 120, "Change", 1); fl_set_object_callback (ob, change, 0);
  gone = button (FL_NORMAL_BUTTON, 110, 120, "Free", 1); fl_set_object_callback (gone, free_me, 0);
  /* something XForms paints on top: the button below is painted too */
  button (FL_NORMAL_BUTTON, 210, 120, "Under", 1);
  fl_add_box (FL_FLAT_BOX, 280, 125, 14, 14, "");
  fl_set_object_color (fl_add_box (FL_FLAT_BOX, 280, 125, 14, 14, ""), FL_RED, FL_RED);
  /* narrower than its label, and another close below: both whole */
  fl_add_checkbutton (FL_PUSH_BUTTON, 10, 150, 20, 20, "Narrow label");
  fl_add_checkbutton (FL_PUSH_BUTTON, 10, 165, 90, 20, "Close below");
  input = fl_add_input (FL_NORMAL_INPUT, 110, 185, 150, 28, "Input:");
  slider = fl_add_slider (FL_HOR_SLIDER, 10, 230, 200, 24, "slider");
  fl_set_slider_return (slider, FL_RETURN_CHANGED);
  fl_set_object_callback (slider, slide, 0);
  bar = fl_add_slider (FL_HOR_PROGRESS_BAR, 10, 275, 200, 22, "half");
  fl_set_object_lalign (bar, FL_ALIGN_CENTER | FL_ALIGN_INSIDE);
  fl_end_form ();
  fl_show_form (form, FL_PLACE_GEOMETRY, FL_FULLBORDER, "Buttons");
  fl_add_timeout (5000, done, NULL);
  for (;;) fl_do_forms ();   /* the input returns, having no callback */
  return 1;
}
