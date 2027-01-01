/* XForms regression test: choices, selects, counters, scroll bars, browser
 * sliders, value sliders, arrow buttons and tab folders are Qt widgets
 * (src/xforms_qt/xfq_btn.c) while XForms keeps the values, decides what the
 * mouse does and calls the callbacks. */
#include <forms.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char seen[1024];
static FL_OBJECT *counter, *bar, *val, *folder;

static void add (const char *s) { strncat (seen, s, sizeof seen - strlen (seen) - 1); }

static void choice_cb (FL_OBJECT *ob, long arg)
{
  char buf[80];
  (void) arg;
  snprintf (buf, sizeof buf, "%s=%d:%s ", ob->label, fl_get_choice (ob), fl_get_choice_text (ob));
  add (buf);
}

static int entry_cb (FL_POPUP_RETURN *r) { (void) r; add ("entry "); return 1; }

static void select_cb (FL_OBJECT *ob, long arg)
{
  FL_POPUP_RETURN *r = fl_get_select_item (ob);
  (void) arg;
  add (r->label);
  add (" ");
}

static void button_cb (FL_OBJECT *ob, long arg) { (void) arg; add (ob->label); add (" "); }

static void done (int id, void *data)
{
  const char *want = "Fruit=3:50%% Plum Drop=2:two entry Blue Red @8> ";
  char buf[200];
  double b = fl_get_scrollbar_value (bar), v = fl_get_slider_value (val);
  int ok;
  (void) id; (void) data;
  snprintf (buf, sizeof buf, "counter %g bar %.2f slider %.2f folder %d", fl_get_counter_value (counter), b, v,
            fl_get_active_folder_number (folder));
  ok = !strcmp (seen, want) && fl_get_counter_value (counter) == 9 && b > 0.9 && v > 0.4 && v < 0.65
       && fl_get_active_folder_number (folder) == 2;
  printf ("%s\n%s\n%s\n", seen, buf, ok ? "ok" : "FAILED");
  fflush (stdout);
  _exit (!ok);
}

static FL_FORM *page (const char *text)
{
  FL_FORM *f = fl_bgn_form (FL_FLAT_BOX, 180, 70);
  fl_add_button (FL_NORMAL_BUTTON, 20, 20, 90, 26, text);
  fl_end_form ();
  return f;
}

int main (int argc, char **argv)
{
  FL_OBJECT *ob;
  FL_FORM *form;
  alarm (25);
  setenv ("MOTIFQT_SCRIPT",
          "wait 500; shot xformschoices.png; click Fruit; wait 150; shot xformschoices-2.png; click Fruit row 3; wait 100;"
          " click Drop; wait 100; click Drop row 1; wait 100;"
          " click Colour; wait 150; click Colour row 2; wait 100;"
          " click screen 2 300 20; wait 100;"                        /* previous entry; Green is disabled */
          " click Count-3; wait 100; click Count-3; wait 100; click Count-4; wait 100; click Count-2; wait 100;"
          " drag Bar 60 10 130 10; wait 100; drag Value 30 10 80 10; wait 100;"
          " click screen 1 240 100; wait 100; click Two; wait 200; shot xformschoices-3.png", 0);
  fl_initialize (&argc, argv, "XformsChoices", 0, 0);
  form = fl_bgn_form (FL_UP_BOX, 380, 300);
  ob = fl_add_choice (FL_NORMAL_CHOICE, 60, 10, 110, 26, "Fruit");
  fl_addto_choice (ob, "Apple|Pear%l|50%% Plum");
  fl_set_object_callback (ob, choice_cb, 0);
  ob = fl_add_choice (FL_DROPLIST_CHOICE, 60, 45, 110, 26, "Drop");
  fl_addto_choice (ob, "one|two|three");
  fl_set_object_callback (ob, choice_cb, 0);
  ob = fl_add_select (FL_MENU_SELECT, 250, 10, 110, 26, "Colour");
  fl_add_select_items (ob, "Red|Green%d");
  fl_add_select_items (ob, "Blue%f", entry_cb);
  fl_set_object_callback (ob, select_cb, 0);
  counter = fl_add_counter (FL_NORMAL_COUNTER, 20, 85, 190, 26, "Count");
  fl_set_counter_step (counter, 1, 8);
  fl_set_counter_bounds (counter, 0, 100);
  fl_set_counter_precision (counter, 0);
  fl_set_counter_value (counter, 0);
  ob = fl_add_button (FL_NORMAL_BUTTON, 230, 85, 26, 26, "@8>");
  fl_set_object_callback (ob, button_cb, 0);
  fl_add_scrollbutton (FL_TOUCH_BUTTON, 265, 85, 26, 26, "2");
  bar = fl_add_scrollbar (FL_HOR_SCROLLBAR, 20, 140, 190, 20, "Bar");
  fl_set_scrollbar_bounds (bar, 0, 1);
  fl_set_scrollbar_value (bar, 0.3);
  fl_set_scrollbar_size (bar, 0.3);
  val = fl_add_valslider (FL_HOR_BROWSER_SLIDER, 20, 180, 190, 20, "Value");
  fl_set_slider_value (val, 0.1);
  fl_add_scrollbar (FL_VERT_THIN_SCROLLBAR, 340, 60, 18, 130, "");
  folder = fl_add_tabfolder (FL_TOP_TABFOLDER, 20, 215, 200, 80, "");
  fl_end_form ();
  fl_addto_tabfolder (folder, "One", page ("first"));
  fl_addto_tabfolder (folder, "Two", page ("second"));
  fl_show_form (form, FL_PLACE_GEOMETRY, FL_FULLBORDER, "Choices");
  fl_add_timeout (5500, done, NULL);
  for (;;) fl_do_forms ();
  return 1;
}
