/*
 * Motif on Qt - scripted input for headless testing.
 *
 * MOTIFQT_SCRIPT="wait 500; key Ctrl+N; click quit; ..." runs these steps
 * one after another (starting once the event loop runs):
 *   wait <ms>                      pause
 *   key [<widget>] <keys>          key presses (QKeySequence syntax: n, Ctrl+Q, PgDown)
 *   click <widget> [1|2|3] [x y]   press and release a mouse button
 *   click <list> row <n> [double] [ctrl] [shift] [arrow]  click row n (from 0) of a Qt
 *                                  list or tree view (arrow: a tree row's open / close arrow)
 *   drag <widget> x1 y1 x2 y2      drag with button 1 held
 *   type <widget> <text>           type text
 *   dialog [<answer>]              answer the open Qt dialog (mq_dialogs.h):
 *                                  a file, a button, text, a colour, a font;
 *                                  no answer cancels ("file" is the same)
 *   shot <file.png>                save the top-level windows
 *   dump                           print the widget tree
 *   quit                           exit(0)
 * <widget> is a Motif widget name (the first match, searching all windows),
 * optionally a path such as toolBar.quit, or the text a button or label
 * shows; click also finds XForms objects and XView panel items by their
 * labels (x y are then within the object).
 * Licensed under the LGPL 2.1 or later; see LICENSE.LGPL.
 */
#include <QAbstractItemView>
#include <QTreeView>
#include <QFileDialog>
#include <QMenu>
#include <QPointer>
#include <QMouseEvent>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QAbstractButton>
#include <QComboBox>
#include <QInputDialog>
#include <QColorDialog>
#include <QFontDialog>
#include <QKeyEvent>
#include "private.h"
#include <QInputMethodEvent>
#include <cstdio>

void mq_dump_widgets ();
void mq_save_windows (const QString &file);

/* a widget by the text it shows: a button's or label's text, a window's
   title (XView and XForms objects have labels, not Motif names) */
static QString shown_text (QString t) { return t.remove ('&').trimmed (); }
static QWidget *find_by_text (const QList<QWidget *> &scope, const QString &text)
{
  for (QWidget *r : scope) {
    if (r->isWindow () && r->windowTitle () == text) return r;
    QList<QWidget *> all = r->findChildren<QWidget *> ();
    all.prepend (r);
    for (QWidget *w : all) {
      if (!w->isVisible ()) continue;
      if (auto *b = qobject_cast<QAbstractButton *> (w); b && shown_text (b->text ()) == text) return w;
      if (auto *l = qobject_cast<QLabel *> (w); l && shown_text (l->text ()) == text) return w;
    }
  }
  return nullptr;
}

/* an object a toolkit draws itself (XForms), by its label: the window it
 * is in, and where (xforms_script.c) */
extern "C" int mq_xforms_find (const char *label, unsigned long *window, int *x, int *y, int *w, int *h);
QWidget *mq_window_qwidget (Window win);
/* XView panel items (src/xview_compat.c, in the XView archive: absent
 * unless the program links XView) */
extern "C" int mq_xview_find (const char *label, unsigned long *window, int *x, int *y, int *w, int *h) __attribute__ ((weak));
static QWidget *find_drawn (const QString &text, QRect *where)
{
  unsigned long win = 0;
  int x, y, w, h;
  QByteArray l = text.toLocal8Bit ();
  if (!mq_xforms_find (l.constData (), &win, &x, &y, &w, &h)
      && !(mq_xview_find && mq_xview_find (l.constData (), &win, &x, &y, &w, &h))) return nullptr;
  *where = QRect (x, y, w, h);
  return mq_window_qwidget (win);
}

static QWidget *find_widget (const QString &spec)
{
  QStringList path = spec.split ('.');
  QList<QWidget *> roots;
  for (QWidget *t : QApplication::topLevelWidgets ()) if (t->isVisible ()) roots << t;
  QList<QWidget *> scope = roots;
  QWidget *found = nullptr;
  for (const QString &part : path) {
    found = nullptr;
    for (QWidget *r : scope) {
      if (r->objectName () == part) { found = r; break; }
      QList<QWidget *> kids = r->findChildren<QWidget *> (part);
      for (QWidget *k : kids) if (k->isVisible ()) { found = k; break; }
      if (found) break;
    }
    if (!found) found = find_by_text (scope, part);
    if (!found) return nullptr;
    scope = { found };
  }
  return found;
}

static QWidget *focus_target ()
{
  if (QWidget *p = QApplication::activePopupWidget ()) return p;   /* an open menu has the keyboard */
  if (QWidget *f = QApplication::focusWidget ()) return f;
  if (QWidget *a = QApplication::activeWindow ()) return a;
  for (QWidget *t : QApplication::topLevelWidgets ()) if (t->isVisible () && !qobject_cast<QMenu *> (t)) return t;
  return nullptr;
}

static void send_keys (QWidget *target, const QKeySequence &seq)
{
  for (int i = 0; i < seq.count (); i++) {
    QKeyCombination kc = seq[i];
    QString text;
    int k = kc.key ();
    if (k >= 0x20 && k < 0x7f && !(kc.keyboardModifiers () & (Qt::ControlModifier | Qt::AltModifier))) {
      QChar c (k);
      text = (kc.keyboardModifiers () & Qt::ShiftModifier) ? c.toUpper () : c.toLower ();
    }
    /* what a keyboard sends with these */
    if (!(kc.keyboardModifiers () & (Qt::ControlModifier | Qt::AltModifier))) {
      if (k == Qt::Key_Tab) text = QStringLiteral ("\t");
      else if (k == Qt::Key_Return || k == Qt::Key_Enter) text = QStringLiteral ("\r");
      else if (k == Qt::Key_Escape) text = QString (QChar (0x1b));
    }
    QWidget *t = QApplication::activePopupWidget () ? QApplication::activePopupWidget () : target;
    QKeyEvent press (MQ_QKeyPress, k, kc.keyboardModifiers (), text);
    QKeyEvent release (MQ_QKeyRelease, k, kc.keyboardModifiers (), text);
    QApplication::sendEvent (t, &press);
    QApplication::sendEvent (t, &release);
  }
}

/* a menu bar item by its labels (File/Open...), mnemonic markers ignored;
   each menu on the way is told it is about to show (programs fill menus
   then, Motif's cascading callbacks) */
static QString plain_label (QString t) { return t.remove ('&').trimmed (); }
static QAction *find_menu_action (const QStringList &path)
{
  for (QWidget *top : QApplication::topLevelWidgets ()) {
    if (!top->isVisible ()) continue;
    for (QMenuBar *bar : top->findChildren<QMenuBar *> ()) {
      QList<QAction *> level = bar->actions ();
      QAction *found = nullptr;
      for (const QString &part : path) {
        found = nullptr;
        for (QAction *act : level)
          if (plain_label (act->text ()) == plain_label (part)) { found = act; break; }
        if (!found) break;
        if (found->menu ()) {
          Q_EMIT found->menu ()->aboutToShow ();
          level = found->menu ()->actions ();
        }
      }
      if (found) return found;
    }
  }
  return nullptr;
}

static void run_step (QStringList &steps)
{
  while (!steps.isEmpty ()) {
    QString step = steps.takeFirst ().trimmed ();
    if (step.isEmpty ()) continue;
    QStringList a = step.split (' ', Qt::SkipEmptyParts);
    QString cmd = a.takeFirst ();
    /* input may open a modal loop (a dialog the program runs until it is
     * closed, as NEdit's Open does): the rest of the script is scheduled
     * first, so it goes on inside that loop */
    if (cmd == "key" || cmd == "click" || cmd == "type" || cmd == "drag" || cmd == "menu" || cmd == "popup") {
      QStringList rest = steps;
      steps.clear ();
      QTimer::singleShot (0, qApp, [rest] () mutable { run_step (rest); });
    }
    if (cmd == "wait") {
      QTimer::singleShot (a.value (0).toInt (), qApp, [steps] () mutable { run_step (steps); });
      return;
    } else if (cmd == "key") {
      QWidget *t = a.size () > 1 ? find_widget (a.takeFirst ()) : focus_target ();
      if (!t) { fprintf (stderr, "script: no widget for: %s\n", qPrintable (step)); continue; }
      QKeySequence seq (a.join (' '), QKeySequence::PortableText);
      if (seq.isEmpty ()) seq = QKeySequence (a.join (' '));
      /* a key the application binds as a shortcut goes through Qt's shortcut map */
      bool handled = false;
      {
        /* menu accelerators live on actions that may not be children of the window */
        for (QWidget *top : QApplication::allWidgets ())
          for (QAction *act : top->actions ())
            if (!handled && act->shortcut () == seq && act->isEnabled ()) { act->trigger (); handled = true; }
      }
      if (!handled) send_keys (t, seq);
    } else if (cmd == "click" && a.value (1) == "row" && a.size () > 2) {
      /* "click <list> row <n> [double]": the middle of row n (from 0) of a
       * Qt list view, or entry n of a combo box (toolkits' list boxes, include/mq_widgets.h) */
      QWidget *named = find_widget (a.value (0));
      if (auto *cb = qobject_cast<QComboBox *> (named)) {   /* picks the entry */
        int n = a[2].toInt ();
        if (n < 0 || n >= cb->count ()) { fprintf (stderr, "script: no row for: %s\n", qPrintable (step)); continue; }
        cb->setCurrentIndex (n);
        emit cb->activated (n);
        continue;
      }
      auto *v = qobject_cast<QAbstractItemView *> (named);
      if (!v && named) v = named->findChild<QAbstractItemView *> ();   /* the list inside a toolkit widget */
      QModelIndex i = v ? v->model ()->index (a[2].toInt (), 0) : QModelIndex ();
      auto *tv = qobject_cast<QTreeView *> (v);
      if (tv) {   /* a tree: rows in the order shown */
        i = tv->model ()->index (0, 0);
        for (int n = a[2].toInt (); n > 0 && i.isValid (); n--) i = tv->indexBelow (i);
      }
      if (!i.isValid ()) { fprintf (stderr, "script: no row for: %s\n", qPrintable (step)); continue; }
      v->scrollTo (i);
      QWidget *vp = v->viewport ();
      QPointF pos = v->visualRect (i).center ();
      if (tv && a.mid (3).contains ("arrow"))   /* its open / close arrow */
        pos = QPointF (v->visualRect (i).left () - tv->indentation () / 2.0, pos.y ());
      QPointF global = vp->mapToGlobal (pos);
      bool twice = a.mid (3).contains ("double");
      Qt::KeyboardModifiers mods = (a.mid (3).contains ("ctrl") ? Qt::ControlModifier : Qt::NoModifier)
                                   | (a.mid (3).contains ("shift") ? Qt::ShiftModifier : Qt::NoModifier);
      for (int n = 0; n < (twice ? 2 : 1); n++) {
        QMouseEvent press (n ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress, pos, global, Qt::LeftButton,
                           Qt::LeftButton, mods);
        QMouseEvent release (QEvent::MouseButtonRelease, pos, global, Qt::LeftButton, Qt::NoButton, mods);
        QApplication::sendEvent (vp, &press);
        QApplication::sendEvent (vp, &release);
      }
    } else if (cmd == "click") {
      /* "click screen <button> x y": whatever window is at x y on the
       * screen (toolkits drawing their own widgets have no Qt ones) */
      bool screen = a.value (0) == "screen" && a.size () > 3;
      QWidget *t = screen ? QApplication::widgetAt (QPoint (a[2].toInt (), a[3].toInt ())) : find_widget (a.value (0));
      QRect drawn;
      if (!t && !screen) t = find_drawn (a.value (0), &drawn);
      if (!t) { fprintf (stderr, "script: no widget for: %s\n", qPrintable (step)); continue; }
      int b = a.size () > 1 ? a[1].toInt () : 1;
      Qt::MouseButton button = b == 3 ? Qt::RightButton : b == 2 ? Qt::MiddleButton : Qt::LeftButton;
      QRect area = drawn.isNull () ? t->rect () : drawn;
      QPointF pos = screen ? QPointF (t->mapFromGlobal (QPoint (a[2].toInt (), a[3].toInt ())))
                  : a.size () > 3 ? QPointF (area.x () + a[2].toInt (), area.y () + a[3].toInt ()) : QPointF (area.center ());
      QPointF global = t->mapToGlobal (pos);
      /* the pointer gets there first, as a real click's does (toolkits
       * that track the object under the pointer, XForms, need it) */
      QCursor::setPos (global.toPoint ());
      QMouseEvent move (QEvent::MouseMove, pos, global, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (t, &move);
      /* a real click gives the focus to what takes it */
      if (t->isEnabled () && (t->focusPolicy () & Qt::ClickFocus)) t->setFocus (Qt::MouseFocusReason);
      QMouseEvent press (QEvent::MouseButtonPress, pos, global, button, button, Qt::NoModifier);
      QMouseEvent release (QEvent::MouseButtonRelease, pos, global, button, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (t, &press);
      QApplication::sendEvent (t, &release);
    } else if (cmd == "drag") {
      QWidget *t = find_widget (a.value (0));
      if (!t || a.size () < 5) { fprintf (stderr, "script: bad step: %s\n", qPrintable (step)); continue; }
      QPointF p1 (a[1].toInt (), a[2].toInt ()), p2 (a[3].toInt (), a[4].toInt ());
      QMouseEvent press (QEvent::MouseButtonPress, p1, t->mapToGlobal (p1), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent (t, &press);
      for (int i = 1; i <= 8; i++) {
        QPointF p = p1 + (p2 - p1) * i / 8.0;
        QMouseEvent move (QEvent::MouseMove, p, t->mapToGlobal (p), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (t, &move);
      }
      QMouseEvent release (QEvent::MouseButtonRelease, p2, t->mapToGlobal (p2), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (t, &release);
    } else if (cmd == "type") {
      QWidget *t = find_widget (a.value (0));
      if (!t) { fprintf (stderr, "script: no widget for: %s\n", qPrintable (step)); continue; }
      t->setFocus ();
      QString text = step.section (' ', 2);
      for (QChar c : text) {
        QKeyEvent press (MQ_QKeyPress, c.toUpper ().unicode (), Qt::NoModifier, QString (c));
        QKeyEvent release (MQ_QKeyRelease, c.toUpper ().unicode (), Qt::NoModifier, QString (c));
        QApplication::sendEvent (t, &press);
        QApplication::sendEvent (t, &release);
      }
    } else if (cmd == "preedit" || cmd == "commit") {
      /* what an input method sends: pre-edit text, or committed text */
      QWidget *t = find_widget (a.value (0));
      if (!t) { fprintf (stderr, "script: no widget for: %s\n", qPrintable (step)); continue; }
      t->setFocus ();
      QString text = step.section (' ', 2);
      QInputMethodEvent e (cmd == "preedit" ? text : QString (), {});
      if (cmd == "commit") e.setCommitString (text);
      QApplication::sendEvent (t, &e);
    } else if (cmd == "menu") {
      QString path = step.mid (4).trimmed ();
      QAction *act = find_menu_action (path.split ('/'));
      if (!act || !act->isEnabled ()) fprintf (stderr, "script: no menu item: %s\n", qPrintable (path));
      else act->trigger ();
    } else if (cmd == "pointer") {
      /* the pointer moves to x y on the screen, over the open popup menu
       * (a menu bar's other title, include/mq_menus.h) or the window under it */
      QPoint g (a.value (0).toInt (), a.value (1).toInt ());
      QWidget *t = QApplication::activePopupWidget ();
      if (!t) t = QApplication::widgetAt (g);
      if (!t) { fprintf (stderr, "script: nothing under the pointer\n"); continue; }
      /* the window the pointer was over is told it left, as a real move
       * would (Qt sends no Leave for synthesized moves) */
      static QPointer<QWidget> hovered;
      if (hovered && hovered != t && !hovered->isAncestorOf (t)) {
        QEvent leave (QEvent::Leave);
        QApplication::sendEvent (hovered, &leave);
      }
      hovered = t;
      QMouseEvent e (QEvent::MouseMove, QPointF (t->mapFromGlobal (g)), QPointF (g), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (t, &e);
    } else if (cmd == "popup") {
      /* the open popup menu (include/mq_menus.h, FOX's and FLTK's): the
       * item by its labels through submenus (Edit/Copy), shortcut text and
       * mnemonic markers ignored; no path closes it */
      QString path = step.mid (5).trimmed ();
      QMenu *menu = qobject_cast<QMenu *> (QApplication::activePopupWidget ());
      if (!menu)   /* Qt can leave a menu opened right after another closed off its popup list */
        for (QWidget *t : QApplication::topLevelWidgets ())
          if (t->isVisible () && qobject_cast<QMenu *> (t) && !qobject_cast<QMenu *> (t->parentWidget ())) menu = qobject_cast<QMenu *> (t);
      while (menu && qobject_cast<QMenu *> (menu->parentWidget ())
             && !menu->parentWidget ()->isHidden () && menu->parentWidget () != menu)
        menu = qobject_cast<QMenu *> (menu->parentWidget ());   /* from a submenu up to the top */
      if (!menu) fprintf (stderr, "script: no popup menu\n");
      else if (path.isEmpty ()) menu->close ();
      else {
        QAction *found = nullptr;
        QList<QAction *> level = menu->actions ();
        for (const QString &part : path.split ('/')) {
          found = nullptr;
          for (QAction *act : level)
            if (!plain_label (act->text ().section ('\t', 0, 0)).compare (plain_label (part), Qt::CaseInsensitive)) { found = act; break; }
          if (!found) break;
          if (found->menu ()) level = found->menu ()->actions ();
        }
        if (!found || !found->isEnabled () || found->menu ())
          fprintf (stderr, "script: no menu item: %s\n", qPrintable (path));
        else found->trigger ();
      }
    } else if (cmd == "dialog" || cmd == "file") {
      /* the open Qt dialog (include/mq_dialogs.h): answer it, or cancel it
       * with no answer. A file dialog takes a name (typed into its name
       * field, as a user would: selectFile needs the list loaded first),
       * an absolute path or "a" "b" for several; a message box the text
       * of a button; an input dialog the text; a colour dialog a colour
       * (#rrggbb, a name); a font dialog "Family,points[,bold][,italic]" */
      QDialog *dlg = nullptr;
      if (QWidget *m = QApplication::activeModalWidget ()) dlg = qobject_cast<QDialog *> (m);
      if (!dlg)
        for (QWidget *t : QApplication::topLevelWidgets ())
          if (auto *d = qobject_cast<QDialog *> (t); d && d->isVisible ()) dlg = d;
      if (!dlg) { fprintf (stderr, "script: no dialog for: %s\n", qPrintable (step)); continue; }
      QString v = step.section (' ', 1).trimmed ();
      if (auto *box = qobject_cast<QMessageBox *> (dlg)) {
        if (v.isEmpty ()) {
          QKeyEvent esc (MQ_QKeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent (box, &esc);
        } else {
          QAbstractButton *hit = nullptr;
          for (QAbstractButton *b : box->buttons ())
            if (plain_label (b->text ()).compare (plain_label (v), Qt::CaseInsensitive) == 0) hit = b;
          if (hit) hit->click ();
          else fprintf (stderr, "script: no button %s in the message box\n", qPrintable (v));
        }
      } else if (v.isEmpty ()) dlg->reject ();
      else if (auto *fd = qobject_cast<QFileDialog *> (dlg)) {
        if (QLineEdit *name = fd->findChild<QLineEdit *> ("fileNameEdit")) name->setText (v);
        else fd->selectFile (v);
        static_cast<QDialog *> (fd)->accept ();
      } else if (auto *in = qobject_cast<QInputDialog *> (dlg)) {
        in->setTextValue (v);
        in->accept ();
      } else if (auto *cd = qobject_cast<QColorDialog *> (dlg)) {
        cd->setCurrentColor (QColor (v));
        cd->accept ();
      } else if (auto *fnt = qobject_cast<QFontDialog *> (dlg)) {
        QStringList f = v.split (',');
        QFont font (f.value (0).trimmed ());
        if (f.size () > 1) font.setPointSizeF (f[1].trimmed ().toDouble ());
        for (int k = 2; k < f.size (); k++) {
          if (f[k].trimmed () == "bold") font.setWeight (QFont::Bold);
          if (f[k].trimmed () == "italic") font.setItalic (true);
        }
        fnt->setCurrentFont (font);
        fnt->accept ();
      } else dlg->accept ();
    } else if (cmd == "shot") {
      mq_save_windows (a.value (0));
    } else if (cmd == "dump") {
      mq_dump_widgets ();
    } else if (cmd == "quit") {
      fflush (stdout);
      ::exit (0);
    } else {
      fprintf (stderr, "script: unknown step: %s\n", qPrintable (step));
    }
    /* let the program react before the next step */
    QTimer::singleShot (50, qApp, [steps] () mutable { run_step (steps); });
    return;
  }
}

void mq_script_start ()
{
  QString script = qEnvironmentVariable ("MOTIFQT_SCRIPT");
  if (script.isEmpty ()) return;
  QStringList steps = script.split (';');
  QTimer::singleShot (0, qApp, [steps] () mutable { run_step (steps); });
}
