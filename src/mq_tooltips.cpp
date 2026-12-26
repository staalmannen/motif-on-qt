/* Qt's tooltips for toolkits on our Xlib (include/mq_tooltips.h) */
#include "private.h"
#include <QToolTip>
#include <QApplication>
#include <QWidget>
#include <cstdlib>
#include <cstring>
#include "mq_tooltips.h"

extern "C" void mq_xwindows_exit_late ();

/* hideText only starts a delayed hide (a fade), which a toolkit's own
 * loop may not get to: the tooltip label is hidden at once */
static void hide_now ()
{
  QToolTip::hideText ();
  for (QWidget *w : QApplication::topLevelWidgets ())
    if (w->inherits ("QTipLabel") && w->isVisible ()) w->hide ();
}

extern "C" void mq_tooltip_show (Display *, int x_root, int y_root, const char *text)
{
  mq_ensure_app ();
  if (!text || !*text) { hide_now (); return; }
  /* plain text: a toolkit's tip is never rich text */
  QString t = QString::fromUtf8 (text).toHtmlEscaped ().replace ('\n', QLatin1String ("<br>"));
  static bool first = true;
  QToolTip::showText (QPoint (x_root, y_root), QLatin1String ("<p style='white-space:pre'>") + t + QLatin1String ("</p>"));
  /* the tooltip's Qt statics are destroyed at exit before an earlier
   * registered handler: our windows' go first (as for dialogs) */
  if (first) { first = false; mq_xwindows_exit_late (); }
}

extern "C" void mq_tooltip_hide (void)
{
  if (qApp) hide_now ();
}

extern "C" char *mq_tooltip_text (void)
{
  bool shown = false;
  if (qApp)
    for (QWidget *w : QApplication::topLevelWidgets ())
      if (w->inherits ("QTipLabel") && w->isVisible ()) shown = true;
  if (!shown) return nullptr;
  QString html = QToolTip::text ();
  /* back to the plain text given */
  html.remove (QLatin1String ("<p style='white-space:pre'>")).remove (QLatin1String ("</p>"));
  html.replace (QLatin1String ("<br>"), QLatin1String ("\n"));
  html.replace (QLatin1String ("&lt;"), QLatin1String ("<")).replace (QLatin1String ("&gt;"), QLatin1String (">"))
      .replace (QLatin1String ("&quot;"), QLatin1String ("\"")).replace (QLatin1String ("&amp;"), QLatin1String ("&"));
  return strdup (html.toUtf8 ().constData ());
}

extern "C" int mq_use_qt_tooltips (void)
{
  const char *e = getenv ("MOTIFQT_TOOLKIT_TOOLTIPS");
  return !(e && *e && strcmp (e, "0") != 0);
}
