/* XForms' popups and goodies as Qt's menus and dialogs (src/xforms_qt/):
 * a script answers each one; the values XForms returns must be the same
 * as with its own popups and forms. */
#include <forms.h>
#include <stdio.h>
#include <string.h>

static int failed;

static void expect (const char *what, int ok)
{
  printf ("%-22s %s\n", what, ok ? "ok" : "FAILED");
  if (!ok) failed = 1;
}

static int gamma_cb (int v) { return v + 100; }

int main (int argc, char **argv)
{
  int sub, pup, r;
  const char *s;
  FL_POPUP *p;
  FL_POPUP_RETURN *pr;

  fl_initialize (&argc, argv, "XformsQt", 0, 0);

  expect ("question", fl_show_question ("Proceed?", 0) == 1);

  /* classic popups: %x values, an item callback, a sub-popup, a check box */
  sub = fl_newpup (None);
  fl_addtopup (sub, "One%x21|Two%x22");
  pup = fl_newpup (None);
  fl_addtopup (pup, "Menu%t|Alpha%b|Beta%m|Gamma%x7%f", sub, gamma_cb);
  expect ("popup item callback", fl_dopup (pup) == 107);
  expect ("popup submenu", fl_dopup (pup) == 22);
  r = fl_dopup (pup);
  expect ("popup check box", r == 1 && (fl_getpup_mode (pup, 1) & FL_PUP_CHECK));

  /* the newer popups */
  p = fl_popup_add (None, NULL);
  fl_popup_add_entries (p, "First%x|Second%x|%l|Third%x", 1L, 2L, 3L);
  pr = fl_popup_do (p);
  expect ("new popup", pr && pr->val == 2 && !strcmp (pr->label, "Second"));

  s = fl_show_input ("Name:", "x");
  expect ("input", s && !strcmp (s, "Ada"));
  expect ("choices", fl_show_choices ("Pick", 3, "One", "Two", "Three", 1) == 2);
  s = fl_show_fselector ("File", "/", "*", NULL);
  expect ("file selector", s && !strcmp (s, "/etc/hosts") && !strcmp (fl_get_filename (), "hosts"));
  return failed;
}
