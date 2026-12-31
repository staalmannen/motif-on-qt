/*
 * XForms browsers as Qt list views (src/xforms_qt/tbox.c): a click
 * selects by XForms' own rules (a hold browser keeps one line, lines
 * marked @N and separators cannot be selected, a multi browser toggles)
 * and the callback sees it as its own click would; a double click calls
 * the double-click callback; lines the program adds and the top line it
 * sets show. Rows are clicked by number (the script's "click <list> row").
 */
#include <forms.h>
#include <stdio.h>
#include <stdlib.h>

static FL_OBJECT *hold, *multi;
static int calls, dbl;

static void cb (FL_OBJECT *ob, long d) { calls++; printf ("callback %s line %d\n", d ? "multi" : "hold", fl_get_browser (ob)); }
static void dblcb (FL_OBJECT *ob, long d) { dbl = fl_get_browser (ob); }

static void check (int id, void *data)
{
  int sel_hold = fl_get_browser (hold);
  int m2 = fl_isselected_browser_line (multi, 2), m3 = fl_isselected_browser_line (multi, 3),
      m4 = fl_isselected_browser_line (multi, 4);
  int ok = sel_hold == 4 && m2 && !m3 && m4 && dbl == 4 && calls >= 4 && fl_get_browser_topline (multi) == 1;
  printf ("hold %d  multi 2:%d 3:%d 4:%d  dbl %d  calls %d  top %d\n", sel_hold, m2, m3, m4, dbl, calls,
          fl_get_browser_topline (multi));
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
}

static void more (int id, void *data)
{
  fl_add_browser_line (multi, "added later");
  fl_set_browser_topline (multi, 1);
}

int main (int argc, char **argv)
{
  /* rows are about 20 pixels high in Qt's list: row r is at y = 10 + 20 r.
   * hold: click line 2 (@N: refused), line 3 (separator: refused), line 1,
   * then double-click line 4. multi: click lines 2, 3, 4, then 3 again. */
  /* hold: click line 2 (@N: refused), line 3 (separator: refused), line 1,
   * then double-click line 4. multi: click lines 2, 3, 4, then 3 again. */
  setenv ("MOTIFQT_SCRIPT", "wait 800; click Hold row 1; wait 150; click Hold row 2; wait 150;"
          " click Hold row 0; wait 150; click Hold row 3 double; wait 150;"
          " click Multi row 1; wait 150; click Multi row 2; wait 150; click Multi row 3; wait 150;"
          " click Multi row 2; wait 150; shot xformsbrowser.png", 0);
  fl_initialize (&argc, argv, "Browser", 0, 0);
  FL_FORM *form = fl_bgn_form (FL_UP_BOX, 440, 220);
  hold = fl_add_browser (FL_HOLD_BROWSER, 10, 30, 200, 150, "Hold");
  fl_set_object_callback (hold, cb, 0);
  fl_set_browser_dblclick_callback (hold, dblcb, 0);
  multi = fl_add_browser (FL_MULTI_BROWSER, 230, 30, 200, 150, "Multi");
  fl_set_object_callback (multi, cb, 1);
  fl_end_form ();
  fl_add_browser_line (hold, "@bBold first");
  fl_add_browser_line (hold, "@NNot selectable");
  fl_add_browser_line (hold, "@-");
  fl_add_browser_line (hold, "@cCentred fourth");
  fl_add_browser_line (hold, "@iItalic fifth");
  for (int i = 1; i <= 12; i++) {
    char b[32];
    snprintf (b, sizeof b, "Line %d", i);
    fl_add_browser_line (multi, b);
  }
  fl_show_form (form, FL_PLACE_CENTER, FL_FULLBORDER, "browsers");
  fl_add_timeout (400, more, NULL);
  fl_add_timeout (3500, check, NULL);
  fl_do_forms ();
  return 0;
}
