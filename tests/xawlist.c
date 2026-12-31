/*
 * Athena's List widget as a Qt list view (src/xaw_qt.cpp): items in Xaw's
 * own columns (column-major with verticalList), a click on a row runs the
 * widget's translations at that item (Set() highlights it, Notify() calls
 * the callback with its index and string), XawListHighlight and
 * XawListChange from the program show, and a list in a Viewport keeps the
 * size Xaw computes. Rows are clicked by number (the script's "click
 * <list> row"; the list is named by its widget name).
 */
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>
#include <X11/Xaw/Form.h>
#include <X11/Xaw/List.h>
#include <X11/Xaw/Viewport.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit (1); } } while (0)

static Widget grid, single;
static int calls, last_index = -1;
static char last_string[64];
static String grid_items[] = { "alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta", "theta", "iota", NULL };
static String single_items[] = { "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                 "eleven", "twelve", "thirteen", "fourteen", "fifteen", NULL };
static String changed_items[] = { "red", "green", "blue", NULL };

static void picked (Widget w, XtPointer c, XtPointer d)
{
  XawListReturnStruct *r = (XawListReturnStruct *) d;
  calls++;
  last_index = r->list_index;
  snprintf (last_string, sizeof last_string, "%s", r->string);
}

static void program_sets (XtPointer p, XtIntervalId *id)
{
  XawListChange (single, changed_items, 0, 0, False);
  XawListHighlight (single, 2);
}

static void check (XtPointer p, XtIntervalId *id)
{
  XawListReturnStruct *g = XawListShowCurrent (grid), *s = XawListShowCurrent (single);
  Dimension gw, gh;
  XtVaGetValues (grid, XtNwidth, &gw, XtNheight, &gh, NULL);
  printf ("calls %d last %d \"%s\"  grid current %d  single current %d \"%s\"  grid %dx%d\n", calls, last_index,
          last_string, g->list_index, s->list_index, s->string ? s->string : "", gw, gh);
  CHECK (calls == 2);
  CHECK (last_index == 5 && strcmp (last_string, "zeta") == 0);   /* grid row 5: Xaw's item 5 */
  CHECK (g->list_index == 5);
  CHECK (s->list_index == 2 && strcmp (s->string, "blue") == 0);
  printf ("ok\n");
  exit (0);
}

int main (int argc, char **argv)
{
  XtAppContext app;
  setenv ("MOTIFQT_SCRIPT", "wait 600; click single row 13; wait 200; click grid row 5; wait 200; shot xawlist.png", 0);
  Widget top = XtVaAppInitialize (&app, "XawList", NULL, 0, &argc, argv, NULL, NULL);
  Widget form = XtVaCreateManagedWidget ("form", formWidgetClass, top, NULL);
  grid = XtVaCreateManagedWidget ("grid", listWidgetClass, form, XtNlist, grid_items, XtNdefaultColumns, 3,
                                  XtNforceColumns, True, XtNverticalList, True, NULL);
  XtAddCallback (grid, XtNcallback, picked, NULL);
  Widget vp = XtVaCreateManagedWidget ("vp", viewportWidgetClass, form, XtNfromHoriz, grid, XtNallowVert, True,
                                       XtNheight, 120, XtNwidth, 120, NULL);
  single = XtVaCreateManagedWidget ("single", listWidgetClass, vp, XtNlist, single_items, XtNdefaultColumns, 1,
                                    XtNforceColumns, True, NULL);
  XtAddCallback (single, XtNcallback, picked, NULL);
  XtRealizeWidget (top);
  XtAppAddTimeOut (app, 1600, program_sets, NULL);
  XtAppAddTimeOut (app, 2400, check, NULL);
  XtAppMainLoop (app);
  return 0;
}
