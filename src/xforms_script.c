/* Motif on Qt - XForms objects for the test scripts (MOTIFQT_SCRIPT).
 *
 * XForms draws its objects itself, so "click Quit" finds no Qt widget to
 * click. This looks the object up by its label in XForms' own list of
 * forms and gives the window and rectangle to click on. fli_int, XForms'
 * internal state, is a weak reference: a program without XForms does not
 * link the library for it (and finds nothing).
 * Licensed under the LGPL 2.1 or later; see LICENSE.LGPL. */
#include "config.h"
#include "include/forms.h"
#include "flinternal.h"
#include <string.h>

#pragma weak fli_int

/* a label as shown: a backspace marks the letter before it as underlined
 * (the shortcut), as in "Q\buit" */
static int same_label (const char *ob, const char *text)
{
  for (;; ob++) {
    if (*ob == '\b') continue;
    if (*ob != *text) return 0;
    if (!*ob) return 1;
    text++;
  }
}

int mq_xforms_find (const char *label, unsigned long *window, int *x, int *y, int *w, int *h)
{
  int i;
  if (!&fli_int || !fli_int.forms) return 0;
  for (i = 0; i < fli_int.formnumb; i++) {
    FL_FORM *form = fli_int.forms[i];
    FL_OBJECT *ob;
    if (!form || !form->visible || !form->window) continue;
    for (ob = form->first; ob; ob = ob->next) {
      if (!ob->visible || !ob->label || !same_label (ob->label, label)) continue;
      *window = form->window;
      *x = ob->x; *y = ob->y; *w = ob->w; *h = ob->h;
      return 1;
    }
  }
  return 0;
}
