/*
 * Athena's Paned on our Xt: its insert_child makes a grip for each pane
 * (Xt calls a composite's insert_child once the child is initialized), the
 * grip's colour resource (its "foreground", stored in Core's background)
 * survives, dragging a grip moves the panes apart, and destroying a pane
 * runs the Paned's delete_child, which destroys its grip. Driven by
 * MOTIFQT_SCRIPT, built as plain C, run headless.
 */
#include <X11/IntrinsicP.h>
#include <X11/CoreP.h>
#include <X11/CompositeP.h>
#include <X11/StringDefs.h>
#include <X11/Xaw/Paned.h>
#include <X11/Xaw/Label.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit (1); } } while (0)

static Widget paned, top_pane, mid_pane;
static int top_height;

static int grips (int *managed)
{
  CompositeWidget p = (CompositeWidget) paned;
  Cardinal i;
  int n = 0;
  *managed = 0;
  for (i = 0; i < p->composite.num_children; i++) {
    Widget k = p->composite.children[i];
    if (strcmp (XtClass (k)->core_class.class_name, "Grip")) continue;
    n++;
    if (XtIsManaged (k)) (*managed)++;
    CHECK (k->core.background_pixel == BlackPixelOfScreen (XtScreen (k)));
  }
  return n;
}

static void after_drag (XtPointer p, XtIntervalId *id)
{
  int managed;
  /* the script dragged the first grip 50 pixels down */
  CHECK (top_pane->core.height >= top_height + 40);
  XtDestroyWidget (mid_pane);
  CHECK (grips (&managed) == 2);
  printf ("xawpaned: ok\n");
  exit (0);
}

static void before_drag (XtPointer p, XtIntervalId *id)
{
  int managed;
  /* a grip per pane, the last one's unmanaged */
  CHECK (grips (&managed) == 3);
  CHECK (managed == 2);
  top_height = top_pane->core.height;
  XtAppAddTimeOut (XtWidgetToApplicationContext (paned), 2000, after_drag, NULL);
}

int main (int argc, char **argv)
{
  XtAppContext app;
  Widget top;

  setenv ("MOTIFQT_SCRIPT", "wait 1000;drag grip 4 4 4 54", 0);
  top = XtVaAppInitialize (&app, "XawPaned", NULL, 0, &argc, argv, NULL, NULL);
  paned = XtVaCreateManagedWidget ("paned", panedWidgetClass, top, XtNwidth, 260, XtNheight, 240, NULL);
  top_pane = XtVaCreateManagedWidget ("Top", labelWidgetClass, paned, XtNpreferredPaneSize, 60, NULL);
  mid_pane = XtVaCreateManagedWidget ("Middle", labelWidgetClass, paned, XtNpreferredPaneSize, 80, NULL);
  XtVaCreateManagedWidget ("Bottom", labelWidgetClass, paned, XtNpreferredPaneSize, 60, NULL);
  XtRealizeWidget (top);
  XtAppAddTimeOut (app, 500, before_drag, NULL);
  XtAppMainLoop (app);
  return 1;
}
