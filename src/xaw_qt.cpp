/*
 * Motif on Qt - Athena widgets whose face is a real Qt widget.
 *
 * Label, Command, Toggle, MenuButton, Repeater, Scrollbar, SimpleMenu and
 * its Sme entries, and Paned's Grip keep libXaw's behaviour (translations, actions, callbacks,
 * sizes, radio groups). The canvas hosts a QLabel, QPushButton, QScrollBar
 * or QFrame that follows the desktop theme; the child ignores the pointer
 * so Xaw still receives the events. Xaw's expose is not run for these
 * classes. A subclass that draws itself (its own expose method) is left
 * alone.
 *
 * Licensed under the LGPL 2.1 or later; see LICENSE.LGPL.
 */
#include "private.h"

/* Xm.h's FMT8BIT macro clashes with Xaw's Text.h, included by some of these */
#undef FMT8BIT
#undef FMT16BIT
#include <X11/Xaw/LabelP.h>
#include <X11/Xaw/CommandP.h>
#include <X11/Xaw/ToggleP.h>
#include <X11/Xaw/MenuButtoP.h>
#include <X11/Xaw/RepeaterP.h>
#include <X11/Xaw/ScrollbarP.h>
#include <X11/Xaw/SimpleMenP.h>
#include <X11/Xaw/SmeBSBP.h>
#include <X11/Xaw/SmeLineP.h>
#include <X11/Xaw/GripP.h>
#include <X11/Xaw/Paned.h>
#include <X11/Xaw/TextP.h>
#include <X11/Xaw/TextSrc.h>
#include <X11/Xaw/ListP.h>
#include <mq_widgets.h>
#include <QHash>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QListWidget>

#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionSlider>
#include <QStyleOptionMenuItem>
#include <QApplication>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QPainter>
#include <cstring>
#include <cstdint>
#include <cstdlib>

/* weak: only programs that use these Athena classes link them */
#pragma weak labelClassRec
#pragma weak commandClassRec
#pragma weak toggleClassRec
#pragma weak menuButtonClassRec
#pragma weak repeaterClassRec
#pragma weak scrollbarClassRec
#pragma weak simpleMenuClassRec
#pragma weak smeBSBClassRec
#pragma weak smeLineClassRec
#pragma weak gripClassRec
#pragma weak textClassRec
#pragma weak listClassRec
#pragma weak XawTextReplace
#pragma weak XawTextSetInsertionPoint
#pragma weak XawTextSetSelection
#pragma weak XawTextUnsetSelection
#pragma weak XawTextSourceRead
#pragma weak XawTextSourceScan
#pragma weak XawFmtWide

namespace {
enum Face { NONE, LABEL, COMMAND, TOGGLE, MENU_BUTTON, REPEATER, SCROLLBAR, SIMPLE_MENU, SME, SME_LINE, GRIP, TEXT, LIST };

/* the nearest Athena class this widget's class is, if its class still draws
 * the way that class does (a subclass with its own expose keeps it) */
Face face_of (Widget w)
{
  struct { WidgetClass rec; Face face; } known[] = {
    { &toggleClassRec ? (WidgetClass) &toggleClassRec : nullptr, TOGGLE },
    { &menuButtonClassRec ? (WidgetClass) &menuButtonClassRec : nullptr, MENU_BUTTON },
    { &repeaterClassRec ? (WidgetClass) &repeaterClassRec : nullptr, REPEATER },
    { &commandClassRec ? (WidgetClass) &commandClassRec : nullptr, COMMAND },
    { &labelClassRec ? (WidgetClass) &labelClassRec : nullptr, LABEL },
    { &scrollbarClassRec ? (WidgetClass) &scrollbarClassRec : nullptr, SCROLLBAR },
    { &simpleMenuClassRec ? (WidgetClass) &simpleMenuClassRec : nullptr, SIMPLE_MENU },
    { &gripClassRec ? (WidgetClass) &gripClassRec : nullptr, GRIP },
    { &textClassRec ? (WidgetClass) &textClassRec : nullptr, TEXT },
    { &listClassRec ? (WidgetClass) &listClassRec : nullptr, LIST },
  };
  for (WidgetClass c = w->core.widget_class; c; c = c->core_class.superclass)
    for (const auto &k : known)
      if (k.rec && c == k.rec)
        return w->core.widget_class->core_class.expose == k.rec->core_class.expose ? k.face : NONE;
  return NONE;
}

QColor xcolor (Pixel p) { return mq_color (p); }

/* a palette with the widget's own colours where the program set them (the
 * defaults are the palette's already) */
QPalette palette_for (Widget w, QWidget *qw, Pixel fg, Pixel background)
{
  QPalette pal = QApplication::palette (qw);
  QColor bg = xcolor (background), f = xcolor (fg);
  /* the program's own colours, for the enabled look only: an insensitive
   * widget keeps the style's disabled colours */
  for (auto group : { QPalette::Active, QPalette::Inactive }) {
    if (bg != pal.color (group, QPalette::Window)) {
      pal.setColor (group, QPalette::Window, bg);
      pal.setColor (group, QPalette::Button, bg);
    }
    if (f != pal.color (group, QPalette::WindowText)) {
      pal.setColor (group, QPalette::WindowText, f);
      pal.setColor (group, QPalette::ButtonText, f);
    }
  }
  if (!XtIsSensitive (w)) pal.setCurrentColorGroup (QPalette::Disabled);
  return pal;
}

QFont label_font (Widget w)
{
  LabelWidget lw = (LabelWidget) w;
  if (lw->simple.international && lw->label.fontset) return mq_fontset_qfont (lw->label.fontset);
  if (lw->label.font) return mq_font_for (lw->label.font->fid);
  return QApplication::font ();
}

QString label_text (Widget w)
{
  LabelWidget lw = (LabelWidget) w;
  if (!lw->label.label) return QString ();
  if (lw->label.encoding == XawTextEncodingChar2b) {
    /* two bytes a character */
    QString s;
    const unsigned char *p = (const unsigned char *) lw->label.label;
    for (int i = 0; i + 1 < (int) lw->label.label_len * 2 && (p[i] || p[i + 1]); i += 2) s += QChar ((p[i] << 8) | p[i + 1]);
    return s;
  }
  return mq_mb_decode (lw->label.label);
}

Qt::Alignment label_alignment (Widget w)
{
  switch (((LabelWidget) w)->label.justify) {
  case XtJustifyLeft: return Qt::AlignLeft | Qt::AlignVCenter;
  case XtJustifyRight: return Qt::AlignRight | Qt::AlignVCenter;
  default: return Qt::AlignHCenter | Qt::AlignVCenter;
  }
}


/* a Paned's grip: Qt's splitter handle, its lines across the way the
 * grip moves (a vertical Paned's grips move up and down) */
void paint_grip (Widget w, QWidget *qw, QPainter &p)
{
  /* on its Paned's colour: the grip's own background is Athena's black square */
  Widget pw = XtParent (w) ? XtParent (w) : w;
  QPalette pal = palette_for (w, qw, BlackPixelOfScreen (XtScreen (w)), pw->core.background_pixel);
  XtOrientation o = XtorientVertical;
  if (XtParent (w)) XtVaGetValues (XtParent (w), XtNorientation, &o, NULL);
  p.fillRect (qw->rect (), pal.color (QPalette::Window));
  QStyleOption opt;
  opt.initFrom (qw);
  opt.rect = qw->rect ();
  opt.palette = pal;
  opt.state &= ~(QStyle::State_MouseOver | QStyle::State_HasFocus);
  if (o == XtorientHorizontal) opt.state |= QStyle::State_Horizontal;
  else opt.state &= ~QStyle::State_Horizontal;
  qw->style ()->drawControl (QStyle::CE_Splitter, &opt, &p, qw);
}

class GripFace : public QWidget
{
public:
  GripFace (QWidget *parent, Widget w) : QWidget (parent), w_ (w) {}
protected:
  void paintEvent (QPaintEvent *) override { QPainter p (this); paint_grip (w_, this, p); }
private:
  Widget w_;
};

bool is_class (Widget w, void *rec)
{
  if (!rec) return false;
  for (WidgetClass c = w->core.widget_class; c; c = c->core_class.superclass)
    if (c == (WidgetClass) rec) return true;
  return false;
}

QWidget *face_child (QWidget *canvas)
{
  return canvas->findChild<QWidget *> ("mq-xaw-face", Qt::FindDirectChildrenOnly);
}

/* keeps a face the size of its canvas: a parent can resize the widget
 * (Paned lays its panes out again) without the canvas being painted */
class FaceFollower : public QObject
{
public:
  using QObject::QObject;
protected:
  bool eventFilter (QObject *o, QEvent *e) override
  {
    if (e->type () == QEvent::Resize)
      if (auto *canvas = qobject_cast<QWidget *> (o))
        if (QWidget *c = face_child (canvas)) c->setGeometry (canvas->rect ());
    return false;
  }
};

QWidget *ensure_face (QWidget *canvas, Face face, Widget w)
{
  QWidget *c = face_child (canvas);
  if (c && c->property ("face").toInt () != (int) face) {
    c->hide ();
    c->deleteLater ();
    c = nullptr;
  }
  if (!c && face != SIMPLE_MENU && face != NONE) {
    switch (face) {
    case LABEL:
      c = new QLabel (canvas);
      break;
    case SCROLLBAR:
      c = new QScrollBar (canvas);
      break;
    case GRIP:
      c = new GripFace (canvas, w);
      break;
    case SME_LINE: {
      auto *f = new QFrame (canvas);
      f->setFrameShape (QFrame::HLine);
      f->setFrameShadow (QFrame::Sunken);
      c = f;
      break;
    }
    default:
      c = new QPushButton (canvas);
      break;
    }
    c->setObjectName ("mq-xaw-face");
    c->setProperty ("face", (int) face);
    c->setAttribute (Qt::WA_TransparentForMouseEvents);
    c->setFocusPolicy (Qt::NoFocus);
    c->show ();
    if (!canvas->property ("mq-face-follower").toBool ()) {
      canvas->installEventFilter (new FaceFollower (canvas));
      canvas->setProperty ("mq-face-follower", true);
    }
  }
  if (c) c->setGeometry (canvas->rect ());
  return c;
}

void sync_button (Widget w, QPushButton *b, Face face)
{
  CommandWidget cw = (CommandWidget) w;
  bool set = cw->command.set;
  b->setFont (label_font (w));
  b->setText (label_text (w));
  b->setEnabled (XtIsSensitive (w));
  b->setFlat (false);
  if (face == TOGGLE) {
    b->setCheckable (true);
    b->setChecked (set);
    b->setDown (false);
  } else {
    b->setCheckable (false);
    b->setDown (set);
  }
  Pixmap pix = ((LabelWidget) w)->label.pixmap;
  if (!pix || pix == None) pix = ((LabelWidget) w)->label.left_bitmap;
  b->setIcon (pix && pix != None ? mq_pixmap_qt (pix) : QPixmap ());
  b->setPalette (palette_for (w, b, set ? w->core.background_pixel : cw->label.foreground,
                              set ? cw->label.foreground : w->core.background_pixel));
}

void sync_menu (Widget w, QWidget *canvas)
{
  SimpleMenuWidget smw = (SimpleMenuWidget) w;
  QPalette pal = palette_for (w, canvas, BlackPixelOfScreen (XtScreen (w)), w->core.background_pixel);
  canvas->setAutoFillBackground (true);
  canvas->setPalette (pal);
  QList<Widget> live;
  for (Cardinal i = 0; i < smw->composite.num_children; i++) {
    Widget e = smw->composite.children[i];
    if (XtIsManaged (e)) live.append (e);
  }
  const QList<QWidget *> rows = canvas->findChildren<QWidget *> ("mq-xaw-entry", Qt::FindDirectChildrenOnly);
  for (QWidget *row : rows) {
    Widget e = (Widget) (uintptr_t) row->property ("xaw").toULongLong ();
    if (!live.contains (e)) { row->hide (); row->deleteLater (); }
  }
  for (Widget e : live) {
    QWidget *row = nullptr;
    for (QWidget *c : canvas->findChildren<QWidget *> ("mq-xaw-entry", Qt::FindDirectChildrenOnly))
      if ((Widget) (uintptr_t) c->property ("xaw").toULongLong () == e) { row = c; break; }
    bool line = is_class (e, &smeLineClassRec);
    bool bsb = is_class (e, &smeBSBClassRec);
    if (!line && !bsb) continue;
    if (!row) {
      if (line) {
        auto *f = new QFrame (canvas);
        f->setFrameShape (QFrame::HLine);
        f->setFrameShadow (QFrame::Sunken);
        row = f;
      } else row = new QLabel (canvas);
      row->setObjectName ("mq-xaw-entry");
      row->setProperty ("xaw", (qulonglong) (uintptr_t) e);
      row->setAttribute (Qt::WA_TransparentForMouseEvents);
      row->setFocusPolicy (Qt::NoFocus);
    }
    row->setGeometry (e->core.x, e->core.y, e->core.width, e->core.height);
    row->show ();
    if (!bsb) continue;
    auto *lab = qobject_cast<QLabel *> (row);
    if (!lab) continue;
    SmeBSBObject b = (SmeBSBObject) e;
    bool enabled = XtIsSensitive (e);
    bool selected = enabled && (Widget) smw->simple_menu.entry_set == e;
    lab->setEnabled (enabled);
    lab->setFont (b->sme.international && b->sme_bsb.fontset ? mq_fontset_qfont (b->sme_bsb.fontset)
                  : b->sme_bsb.font ? mq_font_for (b->sme_bsb.font->fid) : canvas->font ());
    lab->setText (b->sme_bsb.label ? mq_mb_decode (b->sme_bsb.label) : QString ());
    lab->setAlignment ((b->sme_bsb.justify == XtJustifyRight ? Qt::AlignRight
                        : b->sme_bsb.justify == XtJustifyCenter ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter);
    lab->setContentsMargins (b->sme_bsb.left_margin, 0, b->sme_bsb.right_margin, 0);
    QPalette ip = pal;
    if (selected) {
      ip.setColor (QPalette::Window, ip.color (QPalette::Highlight));
      ip.setColor (QPalette::WindowText, ip.color (QPalette::HighlightedText));
    }
    lab->setAutoFillBackground (true);
    lab->setPalette (ip);
    if (b->sme_bsb.left_bitmap && b->sme_bsb.left_bitmap != None) lab->setPixmap (mq_pixmap_qt (b->sme_bsb.left_bitmap));
  }
}

/* ----------------------------------------------------------------------
 * Text (and AsciiText): a Qt plain text edit over the widget. Xaw keeps
 * its source, insertion point and selection, which programs read and set:
 * what is typed goes back by XawTextReplace (edit modes and the source's
 * callbacks as for Xaw's own typing), Qt's cursor and selection become
 * Xaw's, and whatever changes Xaw's text (the program, an Xaw action)
 * shows in Qt the next time the widget paints. A key the widget's
 * translations bind to anything but plain editing (a program's
 * "<Key>Return: doit()", Athena's Ctrl/Meta bindings) runs in Xt as
 * before.
 * ---------------------------------------------------------------------- */
struct TextFace {
  MqLineEdit *e = nullptr;
  QString shown;              /* the text Qt shows: Xaw's when last synced */
  long cursor = -1, anchor = -1;
  bool pulling = false;
  bool synced = false;        /* Qt has been given Xaw's text */
};
QHash<Widget, TextFace *> &text_faces = *new QHash<Widget, TextFace *>;

QString text_of (Widget w)
{
  Widget src = ((TextWidget) w)->text.source;
  if (!src) return QString ();
  XawTextPosition end = XawTextSourceScan (src, 0, XawstAll, XawsdRight, 1, True), pos = 0;
  QString s;
  while (pos < end) {
    XawTextBlock b;
    XawTextPosition next = XawTextSourceRead (src, pos, &b, (int) (end - pos));
    if (b.length <= 0 || next <= pos) break;
    if (&XawFmtWide && b.format == XawFmtWide) s += QString::fromWCharArray ((const wchar_t *) b.ptr, b.length);
    else s += QString::fromLatin1 (b.ptr, b.length);
    pos = next;
  }
  return s;
}

/* Qt's change: the part between the common start and end, replaced in Xaw */
void text_pull (Widget w, TextFace *t)
{
  TextWidget tw = (TextWidget) w;
  char *q = mq_line_edit_text (t->e);
  QString now = QString::fromUtf8 (q);
  free (q);
  t->pulling = true;
  if (now != t->shown) {
    const QString &was = t->shown;
    int n = was.size (), m = now.size (), p = 0, e = 0;
    while (p < n && p < m && was[p] == now[p]) p++;
    while (e < n - p && e < m - p && was[n - 1 - e] == now[m - 1 - e]) e++;
    QString ins = now.mid (p, m - p - e);
    XawTextBlock b;
    QByteArray bytes;
    std::wstring wide;
    b.firstPos = 0;
    Widget src = tw->text.source;
    XawTextEditType et = XawtextEdit;
    XtVaGetValues (src, XtNeditType, &et, NULL);
    bool is_wide = false;
    {
      /* a wide source (international) reads back wide blocks */
      XawTextBlock probe;
      XawTextSourceRead (src, 0, &probe, 1);
      is_wide = &XawFmtWide && probe.format == XawFmtWide;
    }
    if (is_wide) {
      wide = ins.toStdWString ();
      b.ptr = (char *) wide.data ();
      b.length = (int) wide.size ();
      b.format = XawFmtWide;
    } else {
      bytes = ins.toLatin1 ();
      b.ptr = bytes.data ();
      b.length = bytes.size ();
      b.format = XawFmt8Bit;
    }
    int r = XawTextReplace (w, p, n - e, &b);
    if (r == XawEditDone) t->shown = text_of (w);
    else t->shown = QString ();   /* refused (read-only): Xaw's text goes back */
    (void) et;
  }
  if (t->shown == now) {
    int c, a;
    mq_line_edit_selection (t->e, &c, &a);
    t->cursor = c; t->anchor = a;
    if (c != tw->text.insertPos) XawTextSetInsertionPoint (w, c);
    if (a != c) XawTextSetSelection (w, qMin (a, c), qMax (a, c));
    else if (tw->text.s.left != tw->text.s.right) XawTextUnsetSelection (w);
  }
  t->pulling = false;
}

void text_notify (MqLineEdit *, int what, void *data)
{
  Widget w = (Widget) data;
  TextFace *t = text_faces.value (w);
  if (!t || !t->synced || R (w)->destroying) return;
  if (what == MQ_EDIT_CHANGED || what == MQ_EDIT_CURSOR) text_pull (w, t);
}

/* keys: Qt types and moves; anything else the translations bind runs in Xt */
class TextKeys : public QObject
{
public:
  Widget w;
  TextKeys (Widget widget, QObject *parent) : QObject (parent), w (widget) {}
protected:
  bool eventFilter (QObject *, QEvent *e) override
  {
    if (e->type () != MQ_QKeyPress && e->type () != MQ_QKeyRelease) return false;
    if (R (w)->destroying) return false;
    auto *ke = static_cast<QKeyEvent *> (e);
    XEvent xe;
    if (!mq_qt_to_xevent (w, e, &xe)) return false;
    static const char *qt_does[] = {
      "insert-char", "newline", "delete-previous-character", "delete-next-character",
      "forward-character", "backward-character", "next-line", "previous-line",
      "beginning-of-line", "end-of-line", "next-page", "previous-page",
      "beginning-of-file", "end-of-file", "forward-word", "backward-word",
      "delete-previous-word", "delete-next-word", "focus-in", "focus-out",
    };
    QList<QByteArray> names;
    bool matched = mq_translation_actions (w, &xe, &names);
    bool qt = matched && !(ke->modifiers () & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    for (const QByteArray &n : names) {
      bool known = false;
      for (const char *k : qt_does) if (n == k) known = true;
      if (!known) qt = false;
    }
    if (qt) return false;
    if (e->type () == MQ_QKeyRelease) return true;
    if (!matched) return true;   /* Xaw does nothing with it either */
    MqEventScope scope (&xe);
    bool consumed = false;
    mq_dispatch_handlers (w, &xe, &consumed);
    if (!consumed && !R (w)->destroying) mq_run_translations (w, &xe);
    if (!R (w)->destroying) if (QWidget *qw = mq_qw (w)) qw->update ();
    return true;
  }
};

void text_forget (Widget w, XtPointer, XtPointer)
{
  TextFace *t = text_faces.take (w);
  if (!t) return;
  mq_line_edit_destroy (t->e);
  delete t;
}

void sync_text (Widget w, QWidget *qw)
{
  TextWidget tw = (TextWidget) w;
  TextFace *t = text_faces.value (w);
  Window win = XtWindow (w);
  if (t && mq_line_edit_parent (t->e) != win) { text_forget (w, nullptr, nullptr); t = nullptr; }
  if (!t) {
    if (!win) return;
    MqLineEdit *e = mq_text_edit_new (XtDisplay (w), win);
    if (!e) return;
    t = new TextFace;
    t->e = e;
    text_faces.insert (w, t);
    mq_line_edit_set_notify (e, text_notify, w);
    XtAddCallback (w, XtNdestroyCallback, text_forget, nullptr);
    if (QWidget *ew = mq_line_edit_qwidget (e)) {
      ew->installEventFilter (new TextKeys (w, ew));
      /* XtSetKeyboardFocus and clicks focus the widget: the editor takes it */
      if (qw) qw->setFocusProxy (ew);
    }
    t->shown = QString (QChar (1));   /* differs from any text: set below */
  }
  if (t->pulling) return;
  int flags = MQ_EDIT_REPORT_CURSOR | MQ_EDIT_TABS;
  XawTextEditType et = XawtextEdit;
  if (tw->text.source) XtVaGetValues (tw->text.source, XtNeditType, &et, NULL);
  if (et == XawtextRead) flags |= MQ_EDIT_READONLY;
  if (tw->text.wrap != XawtextWrapNever) flags |= MQ_EDIT_WRAP;
  /* Athena's scroll bars only where the program asked for them */
  if (tw->text.scroll_vert == XawtextScrollNever) flags |= MQ_EDIT_NO_VSCROLL;
  if (tw->text.scroll_horiz == XawtextScrollNever) flags |= MQ_EDIT_NO_HSCROLL;
  if (!XtIsSensitive (w)) flags |= MQ_EDIT_DISABLED;
  XFontStruct *fs = nullptr;
  if (tw->text.sink) {
    Arg a[1];
    XtSetArg (a[0], XtNfont, &fs);
    XtGetValues (tw->text.sink, a, 1);
  }
  mq_line_edit_set_flags (t->e, flags);
  /* the text's own X font, as Qt's: programs size the widget from it */
  if (fs && fs->fid)
    if (QWidget *ew = mq_line_edit_qwidget (t->e)) {
      QFont f = mq_font_for (fs->fid);
      if (ew->font () != f) ew->setFont (f);
      /* and about Athena's margins (Qt's document margin is wider) */
      if (auto *pe = qobject_cast<QPlainTextEdit *> (ew))
        if (pe->document ()->documentMargin () != 1) pe->document ()->setDocumentMargin (1);
    }
  mq_line_edit_set_geometry (t->e, 0, 0, w->core.width, w->core.height);
  QString s = text_of (w);
  if (s != t->shown) {
    t->shown = s;
    mq_line_edit_set_text (t->e, s.toUtf8 ().constData ());
    t->cursor = t->anchor = -2;
  }
  t->synced = true;
  long c = tw->text.insertPos, a = c;
  if (tw->text.s.left < tw->text.s.right) {
    if (c == tw->text.s.left) a = tw->text.s.right;
    else { c = tw->text.s.right; a = tw->text.s.left; }
  }
  if (c != t->cursor || a != t->anchor) {
    t->cursor = c; t->anchor = a;
    mq_line_edit_set_selection (t->e, (int) c, (int) a);
  }
  mq_line_edit_set_visible (t->e, 1);
}

/* ----------------------------------------------------------------------
 * List: a Qt list view over the widget, its items on Xaw's own grid (the
 * same columns, column-major when verticalList, Xaw's cell size and the
 * list's X font), so the widget keeps the size Xaw computes and a
 * Viewport scrolls it as before. Xaw keeps the items and the highlighted
 * one; a click on a row is sent to the widget's translations as a button
 * event at that item, so Set(), Notify(), Unset() and a program's own
 * actions run as on Xaw's drawing.
 * ---------------------------------------------------------------------- */
QHash<Widget, MqList *> &list_faces = *new QHash<Widget, MqList *>;

void list_forget (Widget w, XtPointer, XtPointer)
{
  if (MqList *l = list_faces.take (w)) mq_list_destroy (l);
}

void list_notify (MqList *, int what, int row, void *data)
{
  Widget w = (Widget) data;
  if (!list_faces.contains (w) || R (w)->destroying || !XtIsRealized (w)) return;
  ListWidget lw = (ListWidget) w;
  int kind = what & MQ_LIST_WHAT_MASK;
  if (kind != MQ_LIST_PRESSED && kind != MQ_LIST_DRAGGED && kind != MQ_LIST_RELEASED) return;
  /* the middle of the item's cell, as Xaw lays it out (no row: below them) */
  int item = row >= 0 && row < lw->list.nitems ? row : lw->list.nitems;
  int nrows = qMax (1, lw->list.nrows), ncols = qMax (1, lw->list.ncols);
  int col = lw->list.vertical_cols ? item / nrows : item % ncols;
  int r = lw->list.vertical_cols ? item % nrows : item / ncols;
  int x = lw->list.internal_width + col * lw->list.col_width + lw->list.col_width / 2;
  int y = lw->list.internal_height + r * lw->list.row_height + lw->list.row_height / 2;
  if (row < 0) y = w->core.height + 1000;
  XEvent xe;
  memset (&xe, 0, sizeof xe);
  Display *dpy = XtDisplay (w);
  static Time last;
  Time t = XtLastTimestampProcessed (dpy);
  if (t <= last) t = last + 1;
  last = t;
  unsigned mods = (what & MQ_LIST_SHIFT ? ShiftMask : 0) | (what & MQ_LIST_CTRL ? ControlMask : 0);
  Window root = RootWindowOfScreen (XtScreen (w)), child;
  int rx = x, ry = y;
  XTranslateCoordinates (dpy, XtWindow (w), root, x, y, &rx, &ry, &child);
  if (kind == MQ_LIST_DRAGGED) {
    XMotionEvent &m = xe.xmotion;
    m.type = MotionNotify; m.display = dpy; m.window = XtWindow (w); m.root = root;
    m.time = t; m.x = x; m.y = y; m.x_root = rx; m.y_root = ry; m.state = mods | Button1Mask; m.same_screen = True;
  } else {
    XButtonEvent &b = xe.xbutton;
    b.type = kind == MQ_LIST_PRESSED ? ButtonPress : ButtonRelease;
    b.display = dpy; b.window = XtWindow (w); b.root = root;
    b.time = t; b.x = x; b.y = y; b.x_root = rx; b.y_root = ry;
    b.state = mods | (kind == MQ_LIST_RELEASED ? Button1Mask : 0);
    b.button = Button1; b.same_screen = True;
  }
  MqEventScope scope (&xe);
  bool consumed = false;
  mq_dispatch_handlers (w, &xe, &consumed);
  if (!consumed && !R (w)->destroying) mq_run_translations (w, &xe);
  if (!R (w)->destroying) if (QWidget *qw = mq_qw (w)) qw->update ();
}

void sync_list (Widget w, QWidget *)
{
  ListWidget lw = (ListWidget) w;
  MqList *l = list_faces.value (w);
  Window win = XtWindow (w);
  if (l && mq_list_parent (l) != win) { list_forget (w, nullptr, nullptr); l = nullptr; }
  if (!l) {
    if (!win) return;
    l = mq_list_new (XtDisplay (w), win);
    if (!l) return;
    list_faces.insert (w, l);
    mq_list_set_notify (l, list_notify, w);
    mq_list_set_name (l, XtName (w));
    XtAddCallback (w, XtNdestroyCallback, list_forget, nullptr);
  }
  if (auto *lv = qobject_cast<QListWidget *> (mq_list_qwidget (l))) {
    /* each only when it changes: setting any of these repaints */
    if (lv->frameShape () != QFrame::NoFrame) {
      lv->setFrameShape (QFrame::NoFrame);
      lv->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
      lv->setVerticalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
      lv->setWrapping (true);
      lv->setResizeMode (QListView::Adjust);
      lv->setUniformItemSizes (true);
      /* not opaque: Qt then still paints the widget under it, which is
       * where Xaw's changes (XawListHighlight, XawListChange, Set()) are
       * synced */
      lv->setAutoFillBackground (false);
      lv->viewport ()->setAutoFillBackground (false);
    }
    QListView::Flow flow = lw->list.vertical_cols ? QListView::TopToBottom : QListView::LeftToRight;
    if (lv->flow () != flow) lv->setFlow (flow);
    QSize cell (qMax (1, lw->list.col_width), qMax (1, lw->list.row_height));
    if (lv->gridSize () != cell) lv->setGridSize (cell);
    if (lw->list.font && lw->list.font->fid) {
      QFont f = mq_font_for (lw->list.font->fid);
      if (lv->font () != f) lv->setFont (f);
    }
    QPalette pal = palette_for (w, lv, lw->list.foreground, w->core.background_pixel);
    if (lv->palette () != pal) lv->setPalette (pal);
  }
  int n = qMax (0, lw->list.nitems);
  QVector<MqListItem> items (n);
  QVector<QByteArray> texts (n);
  for (int i = 0; i < n; i++) {
    texts[i] = lw->list.list && lw->list.list[i] ? mq_mb_decode (lw->list.list[i]).toUtf8 () : QByteArray ();
    items[i].text = texts[i].constData ();
    items[i].flags = i == lw->list.highlight ? MQ_ITEM_SELECTED : 0;
    items[i].color = -1;
  }
  mq_list_set_enabled (l, XtIsSensitive (w));
  /* Xaw's margins round the grid (a scroll area does not keep contents margins) */
  int iw = lw->list.internal_width, ih = lw->list.internal_height;
  mq_list_set_geometry (l, iw, ih, w->core.width - iw, w->core.height - ih);
  mq_list_set_items (l, n ? items.data () : nullptr, n);
  mq_list_set_visible (l, 1);
}

} /* namespace */

bool mq_xaw_qt_face (Widget w)
{
  if (!w || !R (w)->klass->foreign) return false;
  return face_of (w) != NONE;
}

void mq_xaw_sync (Widget w, QWidget *qw)
{
  Face face = face_of (w);
  if (face == NONE || !qw) return;
  if (face == TEXT) { sync_text (w, qw); return; }
  if (face == LIST) { sync_list (w, qw); return; }
  if (face == SIMPLE_MENU) {
    QWidget *old = face_child (qw);
    if (old) { old->hide (); old->deleteLater (); }
    sync_menu (w, qw);
    return;
  }
  QWidget *c = ensure_face (qw, face, w);
  if (!c) return;
  switch (face) {
  case LABEL: {
    auto *lab = qobject_cast<QLabel *> (c);
    if (!lab) break;
    LabelWidget lw = (LabelWidget) w;
    lab->setFont (label_font (w));
    lab->setEnabled (XtIsSensitive (w));
    lab->setAlignment (label_alignment (w));
    lab->setContentsMargins (lw->label.internal_width, lw->label.internal_height, lw->label.internal_width, lw->label.internal_height);
    lab->setPalette (palette_for (w, lab, lw->label.foreground, w->core.background_pixel));
    if (lw->label.pixmap && lw->label.pixmap != None) {
      lab->setPixmap (mq_pixmap_qt (lw->label.pixmap));
      lab->setText (QString ());
    } else {
      lab->setPixmap (QPixmap ());
      lab->setText (label_text (w));
    }
    break;
  }
  case COMMAND:
  case TOGGLE:
  case MENU_BUTTON:
  case REPEATER:
    if (auto *b = qobject_cast<QPushButton *> (c)) sync_button (w, b, face);
    break;
  case SCROLLBAR: {
    auto *sb = qobject_cast<QScrollBar *> (c);
    if (!sb) break;
    ScrollbarWidget sw = (ScrollbarWidget) w;
    bool horizontal = sw->scrollbar.orientation == XtorientHorizontal;
    const int total = 100000;
    float shown = qBound (0.0f, sw->scrollbar.shown, 1.0f);
    float top = qBound (0.0f, sw->scrollbar.top, 1.0f);
    int page = qMax (1, (int) (shown * total));
    sb->setOrientation (horizontal ? Qt::Horizontal : Qt::Vertical);
    sb->setEnabled (XtIsSensitive (w));
    sb->setRange (0, qMax (0, total - page));
    sb->setPageStep (page);
    sb->setValue (qMin (sb->maximum (), (int) (top * total)));
    sb->setPalette (palette_for (w, sb, sw->scrollbar.foreground, w->core.background_pixel));
    break;
  }
  case GRIP:
    c->update ();
    break;
  default:
    break;
  }
}

/* ======================================================================
 * Athena's SimpleMenu as a Qt menu: a menu of plain entries (SmeBSB,
 * SmeLine, blank Sme), popped up with a grab, runs as a Qt menu at the
 * shell's position; the popup callbacks run first (programs set check
 * marks there), the chosen entry's notify method afterwards, as Athena's
 * own notify() action does, then the popdown callbacks. Entries naming a
 * submenu (menuName) become Qt submenus. Other entry classes keep
 * Athena's drawn menu.
 * ====================================================================== */
#include <mq_menus.h>
#pragma weak smeClassRec

static Widget xaw_find_menu (Widget ref, const char *name)
{
  for (Widget w = ref; w; w = XtParent (w))
    if (Widget m = XtNameToWidget (w, name)) return m;
  return nullptr;
}

static bool xaw_menu_plain (Widget shell, int depth)
{
  if (!shell || depth > 6 || !&simpleMenuClassRec || !is_class (shell, &simpleMenuClassRec)) return false;
  CompositeWidget cw = (CompositeWidget) shell;
  int n = 0;
  for (Cardinal i = 0; i < cw->composite.num_children; i++) {
    Widget e = cw->composite.children[i];
    if (!XtIsManaged (e)) continue;
    if (is_class (e, &smeBSBClassRec)) {
      SmeBSBObject b = (SmeBSBObject) e;
      if (b->sme_bsb.menu_name && !xaw_menu_plain (xaw_find_menu (shell, b->sme_bsb.menu_name), depth + 1)) return false;
    } else if (!is_class (e, &smeLineClassRec) && !(&smeClassRec && is_class (e, &smeClassRec))) return false;
    n++;
  }
  return n > 0;
}

static void xaw_menu_icon (MqMenu *m, int id, Pixmap p, QColor fg)
{
  if (!p || p == None) return;
  Window root; int x, y; unsigned w, h, bw, depth = 24;
  XGetGeometry (mq_display, p, &root, &x, &y, &w, &h, &bw, &depth);
  QImage img = mq_pixmap_qt (p).toImage ().convertToFormat (QImage::Format_ARGB32);
  if (img.isNull ()) return;
  if (depth == 1)   /* a bitmap: set bits in the text colour, the rest clear */
    for (int yy = 0; yy < img.height (); yy++) {
      QRgb *row = (QRgb *) img.scanLine (yy);
      for (int xx = 0; xx < img.width (); xx++) row[xx] = qGray (row[xx]) > 127 ? fg.rgba () : 0;
    }
  mq_menu_set_icon (m, id, (const unsigned int *) img.constBits (), img.width (), img.height ());
}

static void xaw_menu_build (MqMenu *m, Widget shell, QVector<Widget> &entries, QVector<Widget> &shells)
{
  shells.append (shell);
  mq_call (shell, XtNpopupCallback, nullptr);
  SimpleMenuWidget smw = (SimpleMenuWidget) shell;
  if (smw->simple_menu.label_string && *smw->simple_menu.label_string)
    mq_menu_add_title (m, mq_mb_decode (smw->simple_menu.label_string).toUtf8 ().constData ());
  QColor fg = QApplication::palette ().color (QPalette::WindowText);
  CompositeWidget cw = (CompositeWidget) shell;
  for (Cardinal i = 0; i < cw->composite.num_children; i++) {
    Widget e = cw->composite.children[i];
    if (!XtIsManaged (e)) continue;
    if (is_class (e, &smeLineClassRec)) { mq_menu_add_separator (m); continue; }
    if (!is_class (e, &smeBSBClassRec)) continue;   /* a blank entry */
    SmeBSBObject b = (SmeBSBObject) e;
    QString label = b->sme_bsb.label ? mq_mb_decode (b->sme_bsb.label) : QString::fromLocal8Bit (XtName (e));
    label.replace ('&', "&&");
    int fl = XtIsSensitive (e) ? 0 : MQ_MENU_DISABLED;
    if (b->sme_bsb.menu_name) {
      xaw_menu_build (mq_menu_add_submenu (m, label.toUtf8 ().constData (), fl),
                      xaw_find_menu (shell, b->sme_bsb.menu_name), entries, shells);
      continue;
    }
    int id = entries.size ();
    entries.append (e);
    mq_menu_add_item (m, label.toUtf8 ().constData (), nullptr, fl, id);
    xaw_menu_icon (m, id, b->sme_bsb.left_bitmap, fg);
  }
}

bool mq_xaw_run_menu (Widget shell, XtGrabKind grab)
{
  if (grab == XtGrabNone || !xaw_menu_plain (shell, 0)) return false;
  QVector<Widget> entries, shells;
  MqMenu *m = mq_menu_new ();
  xaw_menu_build (m, shell, entries, shells);
  Position x = shell->core.x, y = shell->core.y;
  int r = mq_menu_popup (mq_display, m, x, y, 0, -1, nullptr, 0, -1);
  mq_menu_free (m);
  if (r >= 0 && r < entries.size () && XtIsSensitive (entries[r])) {
    Widget e = entries[r];
    SmeObjectClass c = (SmeObjectClass) XtClass (e);
    if (c->sme_class.notify) c->sme_class.notify (e);
  }
  for (int i = shells.size () - 1; i >= 0; i--) mq_call (shells[i], XtNpopdownCallback, nullptr);
  return true;
}
