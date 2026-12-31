/*
 * Athena's Text widget as a Qt plain text edit (src/xaw_qt.cpp): what is
 * typed reaches the source (XawTextReplace: its callback runs, XtNstring
 * reads it back), Return types a new line, a key the program binds to its
 * own action ("<Key>Return: done()") runs it in Xt, Athena's Ctrl bindings
 * (Ctrl+A: beginning-of-line) still work and show, text and insertion
 * points the program sets show, and a read-only text refuses typing.
 */
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>
#include <X11/Xaw/Form.h>
#include <X11/Xaw/AsciiText.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit (1); } } while (0)

static Widget form, big, line, ro;
static int changes, dones;

static char *text_of (Widget w) { String s = NULL; XtVaGetValues (w, XtNstring, &s, NULL); return s; }

static void changed (Widget w, XtPointer c, XtPointer d) { changes++; }
static void done (Widget w, XEvent *e, String *p, Cardinal *n) { dones++; }

static void program_sets (XtPointer p, XtIntervalId *id)
{
  XtVaSetValues (line, XtNstring, "abc", NULL);
  XawTextSetInsertionPoint (line, 3);
}

/* focus moves on as the test progresses (not by the clock: the script
 * starts when the event loop runs, a varying time after these timers) */
static XtAppContext app;
static void check (XtPointer p, XtIntervalId *id);
static void step (XtPointer p, XtIntervalId *id)
{
  static int stage;
  if (stage == 0 && !strcmp (text_of (big), "hix\ny")) { XtSetKeyboardFocus (form, line); stage = 1; }
  else if (stage == 1 && dones == 1) { XtSetKeyboardFocus (form, ro); stage = 2; XtAppAddTimeOut (app, 900, check, NULL); }
  if (stage < 2) XtAppAddTimeOut (app, 50, step, NULL);
}

static void check (XtPointer p, XtIntervalId *id)
{
  printf ("big \"%s\" changes %d  line \"%s\" dones %d  ro \"%s\"\n", text_of (big), changes, text_of (line), dones,
          text_of (ro));
  CHECK (!strcmp (text_of (big), "hix\ny"));
  CHECK (changes >= 3);
  CHECK (!strcmp (text_of (line), "Qabc"));   /* Ctrl+A went to the start; Return ran done() */
  CHECK (dones == 1);
  CHECK (!strcmp (text_of (ro), "fixed"));
  printf ("ok\n");
  exit (0);
}

int main (int argc, char **argv)
{
  setenv ("MOTIFQT_SCRIPT", "wait 700; key x; wait 50; key Return; wait 50; key y; wait 600; "
          "key Ctrl+A; wait 100; key Shift+Q; wait 50; key Return; wait 500; key z", 0);
  Widget top = XtVaAppInitialize (&app, "XawText", NULL, 0, &argc, argv, NULL, NULL);
  static XtActionsRec actions[] = { { "done", done } };
  XtAppAddActions (app, actions, 1);
  form = XtVaCreateManagedWidget ("form", formWidgetClass, top, NULL);
  big = XtVaCreateManagedWidget ("big", asciiTextWidgetClass, form, XtNeditType, XawtextEdit, XtNstring, "hi",
                                 XtNwidth, 260, XtNheight, 80, NULL);
  XtAddCallback (XawTextGetSource (big), XtNcallback, changed, NULL);
  line = XtVaCreateManagedWidget ("line", asciiTextWidgetClass, form, XtNeditType, XawtextEdit, XtNfromVert, big,
                                  XtNwidth, 260, NULL);
  XtOverrideTranslations (line, XtParseTranslationTable ("<Key>Return: done()"));
  ro = XtVaCreateManagedWidget ("ro", asciiTextWidgetClass, form, XtNstring, "fixed", XtNfromVert, line,
                                XtNwidth, 260, NULL);
  XtRealizeWidget (top);
  XtSetKeyboardFocus (form, big);
  XawTextSetInsertionPoint (big, 2);
  XtAppAddTimeOut (app, 400, program_sets, NULL);
  XtAppAddTimeOut (app, 50, step, NULL);
  XtAppMainLoop (app);
  return 0;
}
