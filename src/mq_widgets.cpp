/* Qt widgets inside a toolkit's X windows (include/mq_widgets.h) */
#include "private.h"
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QImage>
#include <QIcon>
#include <QPixmap>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QPointer>
#include <QRegularExpressionValidator>
#include <cstdlib>
#include <cstring>
#include "mq_widgets.h"

QWidget *mq_window_qwidget (Window win);
void mq_queue_xevent (const XEvent &e);
extern "C" void mq_xwindow_child_focus_changed (QWidget *child, bool in);
extern "C" void mq_window_child_focus (QWidget *top, bool in);
extern bool mq_exiting;

extern "C" Atom mq_widget_message_atom (Display *dpy)
{
  static Atom a = None;
  if (a == None) a = XInternAtom (dpy ? dpy : mq_display, "_MOTIF_ON_QT_WIDGET", False);
  return a;
}

struct MqLineEdit {
  QPointer<QWidget> w;
  QLineEdit *line () const { return qobject_cast<QLineEdit *> (w.data ()); }
  QPlainTextEdit *multi () const { return qobject_cast<QPlainTextEdit *> (w.data ()); }
  Window parent = None;
  long id = 0;
  int flags = 0;
  bool quiet = false;   /* a change or focus move the toolkit asked for */
  QRect geometry, clip;
  MqWidgetNotify notify = nullptr;
  void *notify_data = nullptr;
};

namespace {

void notify (MqLineEdit *e, long what);
} /* namespace */

QWidget *mq_line_edit_qwidget (MqLineEdit *e) { return e ? e->w.data () : nullptr; }

namespace {

void notify (MqLineEdit *e, long what)
{
  if (e->notify) { e->notify (e, (int) what, e->notify_data); return; }
  XEvent xe;
  memset (&xe, 0, sizeof xe);
  xe.type = ClientMessage;
  xe.xclient.display = mq_display;
  xe.xclient.window = e->parent;
  xe.xclient.message_type = mq_widget_message_atom (mq_display);
  xe.xclient.format = 32;
  xe.xclient.data.l[0] = e->id;
  xe.xclient.data.l[1] = what;
  mq_queue_xevent (xe);
}

/* the focus and key handling both kinds share */
template <class Base> class Field : public Base {
public:
  MqLineEdit *rec;
  Field (MqLineEdit *r, QWidget *parent) : Base (parent), rec (r) {}
protected:
  /* Tab moves the toolkit's focus: the key goes on to the X window
   * (unless a multi-line field takes tabs) */
  bool event (QEvent *e) override
  {
    if (e->type () == MQ_QKeyPress || e->type () == MQ_QKeyRelease) {
      auto *ke = static_cast<QKeyEvent *> (e);
      int k = ke->key ();
      bool tabs = (rec->flags & MQ_EDIT_TABS) && !(ke->modifiers () & (Qt::ShiftModifier | Qt::ControlModifier));
      if ((k == Qt::Key_Tab && !tabs) || k == Qt::Key_Backtab) { e->ignore (); return false; }
    }
    return Base::event (e);
  }
  bool focusNextPrevChild (bool) override { return false; }
  void focusInEvent (QFocusEvent *e) override
  {
    Base::focusInEvent (e);
    if (e->reason () == Qt::ActiveWindowFocusReason) mq_window_child_focus (this->window (), true);
    if (e->reason () != Qt::ActiveWindowFocusReason) mq_xwindow_child_focus_changed (this, true);
    if (!rec->quiet && e->reason () != Qt::ActiveWindowFocusReason) notify (rec, MQ_EDIT_FOCUS_IN);
  }
  void focusOutEvent (QFocusEvent *e) override
  {
    /* windows destroyed at exit, after Qt's text layout statics */
    if (mq_exiting) { QWidget::focusOutEvent (e); return; }
    Base::focusOutEvent (e);
    if (e->reason () == Qt::ActiveWindowFocusReason) mq_window_child_focus (this->window (), false);
    if (!rec->quiet && e->reason () != Qt::ActiveWindowFocusReason && e->reason () != Qt::PopupFocusReason)
      notify (rec, MQ_EDIT_FOCUS_OUT);
    if (e->reason () != Qt::ActiveWindowFocusReason && e->reason () != Qt::PopupFocusReason)
      mq_xwindow_child_focus_changed (this, false);
  }
};

class Edit : public Field<QLineEdit> {
public:
  Edit (MqLineEdit *r, QWidget *parent) : Field<QLineEdit> (r, parent)
  {
    connect (this, &QLineEdit::textEdited, this, [this] { if (!rec->quiet) notify (rec, MQ_EDIT_CHANGED); });
    auto moved = [this] { if (!rec->quiet && (rec->flags & MQ_EDIT_REPORT_CURSOR)) notify (rec, MQ_EDIT_CURSOR); };
    connect (this, &QLineEdit::cursorPositionChanged, this, moved);
    connect (this, &QLineEdit::selectionChanged, this, moved);
  }
};

class Text : public Field<QPlainTextEdit> {
public:
  Text (MqLineEdit *r, QWidget *parent) : Field<QPlainTextEdit> (r, parent)
  {
    setLineWrapMode (QPlainTextEdit::NoWrap);
    connect (this, &QPlainTextEdit::textChanged, this, [this] { if (!rec->quiet) notify (rec, MQ_EDIT_CHANGED); });
    auto moved = [this] { if (!rec->quiet && (rec->flags & MQ_EDIT_REPORT_CURSOR)) notify (rec, MQ_EDIT_CURSOR); };
    connect (this, &QPlainTextEdit::cursorPositionChanged, this, moved);
    connect (this, &QPlainTextEdit::selectionChanged, this, moved);
  }
protected:
  /* MQ_EDIT_TOOLKIT_MENU: the right button is the toolkit's (ignored, it
   * reaches the parent X window) */
  void mousePressEvent (QMouseEvent *e) override
  {
    if (e->button () == Qt::RightButton && (rec->flags & MQ_EDIT_TOOLKIT_MENU)) { e->ignore (); return; }
    Field<QPlainTextEdit>::mousePressEvent (e);
  }
  void mouseReleaseEvent (QMouseEvent *e) override
  {
    if (e->button () == Qt::RightButton && (rec->flags & MQ_EDIT_TOOLKIT_MENU)) { e->ignore (); return; }
    Field<QPlainTextEdit>::mouseReleaseEvent (e);
  }
  void contextMenuEvent (QContextMenuEvent *e) override
  {
    if (rec->flags & MQ_EDIT_TOOLKIT_MENU) { e->ignore (); return; }
    Field<QPlainTextEdit>::contextMenuEvent (e);
  }
};

QString field_text (MqLineEdit *e)
{
  if (QLineEdit *l = e->line ()) return l->text ();
  if (QPlainTextEdit *t = e->multi ()) return t->toPlainText ();
  return QString ();
}

/* UTF-8 byte offsets and QString positions */
int to_qpos (const QString &s, int bytes)
{
  if (bytes <= 0) return 0;
  QByteArray u = s.toUtf8 ();
  if (bytes >= u.size ()) return s.size ();
  return QString::fromUtf8 (u.left (bytes)).size ();
}
int to_bytes (const QString &s, int pos)
{
  return s.left (qBound (0, pos, (int) s.size ())).toUtf8 ().size ();
}

void apply_clip (MqLineEdit *e)
{
  if (!e->w) return;
  if (e->clip.isNull ()) { e->w->clearMask (); return; }
  QRect c = e->clip.intersected (e->geometry).translated (-e->geometry.topLeft ());
  if (c.size () == e->geometry.size ()) e->w->clearMask ();
  else e->w->setMask (c.isEmpty () ? QRegion (0, 0, 1, 1) : QRegion (c));
}

}  // namespace

extern "C" {

static MqLineEdit *field_new (Window parent, bool multi)
{
  mq_ensure_app ();
  QWidget *pw = mq_window_qwidget (parent);
  if (!pw) return nullptr;
  static long next_id = 1;
  auto *e = new MqLineEdit;
  e->parent = parent;
  e->id = next_id++;
  if (multi) e->w = new Text (e, pw);
  else e->w = new Edit (e, pw);
  e->w->hide ();
  return e;
}

MqLineEdit *mq_line_edit_new (Display *, Window parent) { return field_new (parent, false); }
MqLineEdit *mq_text_edit_new (Display *, Window parent) { return field_new (parent, true); }

void mq_line_edit_destroy (MqLineEdit *e)
{
  if (!e) return;
  if (e->w) {
    e->quiet = true;
    delete e->w.data ();
  }
  delete e;
}

void mq_line_edit_set_notify (MqLineEdit *e, MqWidgetNotify notify, void *data)
{
  if (!e) return;
  e->notify = notify;
  e->notify_data = data;
}

long mq_line_edit_id (MqLineEdit *e) { return e ? e->id : 0; }
Window mq_line_edit_parent (MqLineEdit *e) { return e ? e->parent : None; }

void mq_line_edit_set_geometry (MqLineEdit *e, int x, int y, int width, int height)
{
  if (!e || !e->w) return;
  QRect g (x, y, qMax (1, width), qMax (1, height));
  if (g == e->geometry) return;
  e->geometry = g;
  e->w->setGeometry (g);
  apply_clip (e);
}

void mq_line_edit_set_clip (MqLineEdit *e, int x, int y, int width, int height)
{
  if (!e) return;
  QRect c = width > 0 ? QRect (x, y, width, height) : QRect ();
  if (c == e->clip) return;
  e->clip = c;
  apply_clip (e);
}

void mq_line_edit_set_visible (MqLineEdit *e, int visible)
{
  if (!e || !e->w || !e->w->isHidden () == !!visible) return;   /* its own state: isVisible() also asks its ancestors */
  if (!visible && e->w->hasFocus ()) mq_line_edit_unfocus (e);
  e->w->setVisible (visible);
  if (visible) e->w->raise ();   /* above the toolkit's own child windows */
}

void mq_line_edit_set_flags (MqLineEdit *e, int flags)
{
  if (!e || !e->w || flags == e->flags) return;
  int was = e->flags;
  e->flags = flags;
  QWidget *w = e->w;
  w->setEnabled (!(flags & MQ_EDIT_DISABLED));
  if ((was ^ flags) & MQ_EDIT_MONOSPACE) {
    QFont f = flags & MQ_EDIT_MONOSPACE ? QFontDatabase::systemFont (QFontDatabase::FixedFont) : QApplication::font (w);
    if (w->font ().pixelSize () > 0) f.setPixelSize (w->font ().pixelSize ());
    w->setFont (f);
  }
  if (QPlainTextEdit *t = e->multi ()) {
    t->setReadOnly (flags & MQ_EDIT_READONLY);
    t->setFrameShape (flags & MQ_EDIT_NO_FRAME ? QFrame::NoFrame : QFrame::StyledPanel);
    t->setLineWrapMode (flags & MQ_EDIT_WRAP ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    t->setVerticalScrollBarPolicy (flags & MQ_EDIT_NO_VSCROLL ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    t->setHorizontalScrollBarPolicy (flags & MQ_EDIT_NO_HSCROLL ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    if (flags & MQ_EDIT_TABS) t->setTabStopDistance (t->fontMetrics ().horizontalAdvance (QLatin1Char (' ')) * 8);
    return;
  }
  QLineEdit *l = e->line ();
  l->setReadOnly (flags & MQ_EDIT_READONLY);
  l->setEchoMode (flags & MQ_EDIT_PASSWORD ? QLineEdit::Password : QLineEdit::Normal);
  l->setFrame (!(flags & MQ_EDIT_NO_FRAME));
  l->setAlignment ((flags & MQ_EDIT_RIGHT ? Qt::AlignRight : flags & MQ_EDIT_CENTER ? Qt::AlignHCenter : Qt::AlignLeft)
                   | Qt::AlignVCenter);
  if ((was ^ flags) & (MQ_EDIT_INTEGER | MQ_EDIT_FLOAT)) {
    delete l->validator ();
    if (flags & MQ_EDIT_INTEGER)
      l->setValidator (new QRegularExpressionValidator (QRegularExpression (QStringLiteral ("[+-]?(0[xX][0-9a-fA-F]*|[0-9]*)")), l));
    else if (flags & MQ_EDIT_FLOAT)
      l->setValidator (new QRegularExpressionValidator (
        QRegularExpression (QStringLiteral ("[+-]?[0-9]*\\.?[0-9]*([eE][+-]?[0-9]*)?")), l));
    else
      l->setValidator (nullptr);
  }
}

void mq_line_edit_set_max_length (MqLineEdit *e, int chars)
{
  if (e && e->line ()) e->line ()->setMaxLength (chars > 0 ? chars : 32767);
}

void mq_line_edit_set_font_size (MqLineEdit *e, int pixels)
{
  if (!e || !e->w) return;
  QFont f = e->flags & MQ_EDIT_MONOSPACE ? QFontDatabase::systemFont (QFontDatabase::FixedFont) : QApplication::font (e->w);
  if (pixels > 0) f.setPixelSize (pixels);
  if (f != e->w->font ()) e->w->setFont (f);
}

void mq_line_edit_set_colors (MqLineEdit *e, long text, long background)
{
  if (!e || !e->w) return;
  QPalette p = QApplication::palette (e->w);
  if (text >= 0) p.setColor (QPalette::Text, QColor ((text >> 16) & 0xff, (text >> 8) & 0xff, text & 0xff));
  if (background >= 0) p.setColor (QPalette::Base, QColor ((background >> 16) & 0xff, (background >> 8) & 0xff, background & 0xff));
  e->w->setPalette (p);
}

void mq_line_edit_set_text (MqLineEdit *e, const char *utf8)
{
  if (!e || !e->w) return;
  QString t = QString::fromUtf8 (utf8 ? utf8 : "");
  if (t == field_text (e)) return;
  e->quiet = true;
  if (QLineEdit *l = e->line ()) l->setText (t);
  else e->multi ()->setPlainText (t);
  e->quiet = false;
}

char *mq_line_edit_text (MqLineEdit *e)
{
  QByteArray u = e && e->w ? field_text (e).toUtf8 () : QByteArray ();
  return strdup (u.constData ());
}

void mq_line_edit_set_selection (MqLineEdit *e, int cursor, int anchor)
{
  if (!e || !e->w) return;
  QString t = field_text (e);
  int c = to_qpos (t, cursor), a = to_qpos (t, anchor);
  if (QPlainTextEdit *m = e->multi ()) {
    QTextCursor tc = m->textCursor ();
    tc.setPosition (a);
    tc.setPosition (c, QTextCursor::KeepAnchor);
    e->quiet = true;
    m->setTextCursor (tc);
    m->ensureCursorVisible ();
    e->quiet = false;
    return;
  }
  QLineEdit *l = e->line ();
  e->quiet = true;
  if (c == a) { l->deselect (); l->setCursorPosition (c); }
  /* setSelection (start, length): the cursor ends at start + length */
  else l->setSelection (a, c - a);
  e->quiet = false;
}

void mq_line_edit_selection (MqLineEdit *e, int *cursor, int *anchor)
{
  int c = 0, a = 0;
  if (e && e->w) {
    QString t = field_text (e);
    int qc = 0, qa = 0;
    if (QPlainTextEdit *m = e->multi ()) {
      qc = m->textCursor ().position ();
      qa = m->textCursor ().anchor ();
    } else {
      QLineEdit *l = e->line ();
      qc = qa = l->cursorPosition ();
      if (l->hasSelectedText ()) {
        int s = l->selectionStart (), n = l->selectionLength ();
        qa = qc == s ? s + n : s;
      }
    }
    c = to_bytes (t, qc);
    a = to_bytes (t, qa);
  }
  if (cursor) *cursor = c;
  if (anchor) *anchor = a;
}

void mq_line_edit_focus (MqLineEdit *e)
{
  if (!e || !e->w || e->w->hasFocus () || !e->w->isVisible ()) return;
  e->quiet = true;
  e->w->setFocus (Qt::OtherFocusReason);
  e->quiet = false;
}

void mq_line_edit_unfocus (MqLineEdit *e)
{
  if (!e || !e->w || !e->w->hasFocus ()) return;
  e->quiet = true;
  /* back to the top-level X window, which has the keyboard for the toolkit */
  QWidget *top = e->w->window ();
  if (top && top->focusPolicy () != Qt::NoFocus) top->setFocus (Qt::OtherFocusReason);
  else e->w->clearFocus ();
  e->quiet = false;
}

int mq_line_edit_has_focus (MqLineEdit *e) { return e && e->w && e->w->hasFocus (); }

}  // extern "C"

/* ---- MqList: a Qt list view showing a toolkit's list box ---- */

/* a click in a list or tree view, which take no keyboard focus, is a
 * click in the X window around it: in X that window gets the focus, keys
 * then go to the toolkit (XView's panel moves its keyboard focus by it);
 * focus already inside the window stays where it is */
static void focus_toolkit_window (QWidget *view)
{
  QWidget *p = view->parentWidget ();
  QWidget *f = QApplication::focusWidget ();
  if (p && !(f && (f == p || p->isAncestorOf (f)))) p->setFocus (Qt::MouseFocusReason);
}

struct MqList {
  QPointer<QListWidget> w;
  Window parent = None;
  QRect geometry;
  bool quiet = false;
  MqListNotify notify = nullptr;
  void *data = nullptr;
  QVector<QByteArray> texts;
  QVector<int> flags;
  QVector<long> colors;
  QVector<int> scales;
  QVector<const unsigned int *> icons;
};

namespace {

void list_notify (MqList *l, int what, int row)
{
  if (l->notify && !l->quiet) l->notify (l, what, row, l->data);
}
int list_mods (QMouseEvent *e)
{
  return (e->modifiers () & Qt::ShiftModifier ? MQ_LIST_SHIFT : 0) | (e->modifiers () & Qt::ControlModifier ? MQ_LIST_CTRL : 0);
}

const int SepRole = Qt::UserRole + 1;

class SepDelegate : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint (QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
  {
    if (!i.data (SepRole).toBool ()) { QStyledItemDelegate::paint (p, o, i); return; }
    int y = o.rect.center ().y ();
    p->save ();
    p->setPen (o.palette.color (QPalette::Mid));
    p->drawLine (o.rect.left () + 2, y, o.rect.right () - 2, y);
    p->restore ();
  }
  QSize sizeHint (const QStyleOptionViewItem &o, const QModelIndex &i) const override
  {
    QSize s = QStyledItemDelegate::sizeHint (o, i);
    if (i.data (SepRole).toBool ()) s.setHeight (qMax (4, o.fontMetrics.height () / 2));
    return s;
  }
};

class List : public QListWidget {
public:
  MqList *rec;
  bool held = false;
  int last = -1;
  List (MqList *r, QWidget *parent) : QListWidget (parent), rec (r)
  {
    setFocusPolicy (Qt::NoFocus);
    setSelectionMode (QAbstractItemView::MultiSelection);
    setItemDelegate (new SepDelegate (this));
    setHorizontalScrollMode (QAbstractItemView::ScrollPerPixel);
    setVerticalScrollMode (QAbstractItemView::ScrollPerItem);
    connect (verticalScrollBar (), &QScrollBar::valueChanged, this,
             [this] { if (!held) list_notify (rec, MQ_LIST_SCROLLED, mq_list_top (rec)); });
  }
  int row_at (const QPoint &p)
  {
    QModelIndex i = indexAt (QPoint (qBound (0, p.x (), viewport ()->width () - 1), p.y ()));
    return i.isValid () ? i.row () : -1;
  }
protected:
  /* the toolkit decides what a click selects: Qt only reports it */
  void mousePressEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton) { e->ignore (); return; }
    focus_toolkit_window (this);
    held = true;
    last = row_at (e->position ().toPoint ());
    list_notify (rec, MQ_LIST_PRESSED | list_mods (e), last);
  }
  void mouseMoveEvent (QMouseEvent *e) override
  {
    if (!held) return;
    QPoint p = e->position ().toPoint ();
    /* above or below: scroll a row, as dragging out of a list does */
    if (p.y () < 0 && last > 0) scrollToItem (item (last - 1));
    else if (p.y () >= viewport ()->height () && last >= 0 && last + 1 < count ()) scrollToItem (item (last + 1));
    int r = row_at (QPoint (p.x (), qBound (0, p.y (), viewport ()->height () - 1)));
    if (r != last && r >= 0) { last = r; list_notify (rec, MQ_LIST_DRAGGED, r); }
  }
  void mouseReleaseEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton || !held) return;
    held = false;
    list_notify (rec, MQ_LIST_RELEASED, last);
    list_notify (rec, MQ_LIST_SCROLLED, mq_list_top (rec));
  }
  void mouseDoubleClickEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton) return;
    held = true;
    last = row_at (e->position ().toPoint ());
    list_notify (rec, MQ_LIST_PRESSED | list_mods (e), last);
    if (last >= 0) list_notify (rec, MQ_LIST_ACTIVATED, last);
  }
};

void apply_item (QListWidgetItem *it, const QFont &base, int flags, long color, int scale)
{
  bool sep = flags & MQ_ITEM_SEPARATOR;
  it->setData (SepRole, sep);
  QFont f = flags & MQ_ITEM_MONOSPACE ? QFontDatabase::systemFont (QFontDatabase::FixedFont) : base;
  if (flags & MQ_ITEM_MONOSPACE) {
    if (base.pixelSize () > 0) f.setPixelSize (base.pixelSize ());
    else f.setPointSizeF (base.pointSizeF ());
  }
  f.setBold (flags & MQ_ITEM_BOLD);
  f.setItalic (flags & MQ_ITEM_ITALIC);
  f.setUnderline (flags & MQ_ITEM_UNDERLINE);
  if (scale > 0 && scale != 100) {
    if (f.pixelSize () > 0) f.setPixelSize (qMax (1, f.pixelSize () * scale / 100));
    else f.setPointSizeF (f.pointSizeF () * scale / 100.0);
  }
  it->setFont (f);
  it->setTextAlignment ((flags & MQ_ITEM_CENTER ? Qt::AlignHCenter : flags & MQ_ITEM_RIGHT ? Qt::AlignRight : Qt::AlignLeft)
                        | Qt::AlignVCenter);
  if (color >= 0) it->setForeground (QColor ((color >> 16) & 0xff, (color >> 8) & 0xff, color & 0xff));
  else it->setData (Qt::ForegroundRole, QVariant ());
  Qt::ItemFlags f2 = Qt::ItemIsSelectable;
  if (!(flags & MQ_ITEM_DISABLED) && !sep) f2 |= Qt::ItemIsEnabled;
  it->setFlags (f2);
  it->setSelected (flags & MQ_ITEM_SELECTED);
}

}  // namespace

extern "C" {

MqList *mq_list_new (Display *, Window parent)
{
  mq_ensure_app ();
  QWidget *pw = mq_window_qwidget (parent);
  if (!pw) return nullptr;
  auto *l = new MqList;
  l->parent = parent;
  l->w = new List (l, pw);
  l->w->hide ();
  return l;
}

void mq_list_destroy (MqList *l)
{
  if (!l) return;
  l->quiet = true;
  if (l->w) delete l->w.data ();
  delete l;
}

Window mq_list_parent (MqList *l) { return l ? l->parent : None; }

void mq_list_set_notify (MqList *l, MqListNotify notify, void *data)
{
  if (!l) return;
  l->notify = notify;
  l->data = data;
}

void mq_list_set_geometry (MqList *l, int x, int y, int width, int height)
{
  if (!l || !l->w) return;
  QRect g (x, y, qMax (1, width), qMax (1, height));
  if (g == l->geometry) return;
  l->geometry = g;
  l->quiet = true;
  l->w->setGeometry (g);
  l->quiet = false;
}

void mq_list_set_visible (MqList *l, int visible)
{
  if (!l || !l->w || !l->w->isHidden () == !!visible) return;   /* its own state: isVisible() also asks its ancestors */
  l->w->setVisible (visible);
  if (visible) l->w->raise ();   /* above the toolkit's own child windows (scroll bars) */
}

void mq_list_set_name (MqList *l, const char *name)
{
  if (l && l->w) l->w->setObjectName (QString::fromUtf8 (name ? name : ""));
}

void mq_list_set_enabled (MqList *l, int enabled)
{
  if (l && l->w) l->w->setEnabled (enabled);
}

void mq_list_set_font_size (MqList *l, int pixels)
{
  if (!l || !l->w) return;
  QFont f = QApplication::font (l->w);
  if (pixels > 0) f.setPixelSize (pixels);
  if (f == l->w->font ()) return;
  l->w->setFont (f);
  for (int i = 0; i < l->w->count () && i < l->flags.size (); i++)
    apply_item (l->w->item (i), f, l->flags[i], l->colors[i], l->scales[i]);
}

void mq_list_set_colors (MqList *l, long text, long background)
{
  if (!l || !l->w) return;
  QPalette p = QApplication::palette (l->w);
  if (text >= 0) p.setColor (QPalette::Text, QColor ((text >> 16) & 0xff, (text >> 8) & 0xff, text & 0xff));
  if (background >= 0) p.setColor (QPalette::Base, QColor ((background >> 16) & 0xff, (background >> 8) & 0xff, background & 0xff));
  if (p != l->w->palette ()) l->w->setPalette (p);
}

void mq_list_set_items (MqList *l, const MqListItem *items, int n)
{
  if (!l || !l->w) return;
  QListWidget *w = l->w;
  l->quiet = true;
  int top = mq_list_top (l);
  bool same_count = n == w->count ();
  if (!same_count) {
    /* rows kept as far as the texts agree, the rest replaced */
    while (w->count () > n) delete w->takeItem (w->count () - 1);
    while (w->count () < n) w->addItem (new QListWidgetItem);
    l->texts.resize (n);
    l->flags.resize (n);
    l->colors.resize (n);
    l->scales.resize (n);
    l->icons.resize (n);
    for (int i = 0; i < n; i++) { l->flags[i] = -1; l->icons[i] = nullptr; }   /* refresh all */
  }
  QFont base = w->font ();
  for (int i = 0; i < n; i++) {
    QByteArray t (items[i].text ? items[i].text : "");
    QListWidgetItem *it = w->item (i);
    if (t != l->texts[i] || l->flags[i] == -1) {
      l->texts[i] = t;
      it->setText (items[i].flags & MQ_ITEM_SEPARATOR ? QString () : QString::fromUtf8 (t));
    }
    if (items[i].flags != l->flags[i] || items[i].color != l->colors[i] || items[i].scale != l->scales[i]) {
      l->flags[i] = items[i].flags;
      l->colors[i] = items[i].color;
      l->scales[i] = items[i].scale;
      apply_item (it, base, items[i].flags, items[i].color, items[i].scale);
    }
    if (items[i].icon != l->icons[i] || (l->flags[i] == items[i].flags && !items[i].icon && !it->icon ().isNull ())) {
      l->icons[i] = items[i].icon;
      if (items[i].icon && items[i].icon_width > 0 && items[i].icon_height > 0) {
        QImage img ((const uchar *) items[i].icon, items[i].icon_width, items[i].icon_height, QImage::Format_ARGB32);
        it->setIcon (QIcon (QPixmap::fromImage (img.copy ())));
        if (w->iconSize ().height () < items[i].icon_height || w->iconSize ().width () < items[i].icon_width)
          w->setIconSize (QSize (qMax (w->iconSize ().width (), items[i].icon_width),
                                 qMax (w->iconSize ().height (), items[i].icon_height)));
      } else
        it->setIcon (QIcon ());
    }
  }
  if (same_count && top >= 0) mq_list_set_top (l, top);
  l->quiet = false;
}

void mq_list_set_top (MqList *l, int row)
{
  if (!l || !l->w || row < 0 || row >= l->w->count () || row == mq_list_top (l)) return;
  bool q = l->quiet;
  l->quiet = true;
  l->w->scrollToItem (l->w->item (row), QAbstractItemView::PositionAtTop);
  l->quiet = q;
}

int mq_list_top (MqList *l)
{
  if (!l || !l->w || !l->w->count ()) return 0;
  QModelIndex i = l->w->indexAt (QPoint (1, 1));
  return i.isValid () ? i.row () : 0;
}

int mq_list_row_rect (MqList *l, int row, int *x, int *y, int *width, int *height)
{
  if (!l || !l->w || row < 0 || row >= l->w->count ()) return 0;
  QListWidget *w = l->w;
  /* laid out now, not at the next paint */
  w->doItemsLayout ();
  QRect r = w->visualItemRect (w->item (row));
  if (!r.isValid () || !w->viewport ()->rect ().intersects (r)) return 0;
  QPoint p = w->viewport ()->mapTo (w, r.topLeft ()) + w->pos ();
  *x = p.x (); *y = p.y (); *width = r.width (); *height = r.height ();
  return 1;
}

}  // extern "C"

QWidget *mq_list_qwidget (MqList *l) { return l ? l->w.data () : nullptr; }

/* ---- MqTree: a Qt tree view showing a toolkit's tree ---- */

#include <QTreeWidget>
#include <QHeaderView>

struct MqTree {
  QPointer<QTreeWidget> w;
  Window parent = None;
  QRect geometry;
  bool quiet = false;
  MqTreeNotify notify = nullptr;
  void *data = nullptr;
  QVector<QTreeWidgetItem *> rows;
  QVector<QByteArray> texts;
  QVector<int> depths, flags;
  QVector<const unsigned int *> icons;
};

namespace {

void tree_notify (MqTree *t, int what, int row)
{
  if (t->notify && !t->quiet) t->notify (t, what, row, t->data);
}

int tree_row (QTreeWidgetItem *it)
{
  return it ? it->data (0, Qt::UserRole).toInt () : -1;
}

class Tree : public QTreeWidget {
public:
  MqTree *rec;
  bool held = false;
  int last = -1;
  Tree (MqTree *r, QWidget *parent) : QTreeWidget (parent), rec (r)
  {
    setFocusPolicy (Qt::NoFocus);
    setHeaderHidden (true);
    setColumnCount (1);
    setSelectionMode (QAbstractItemView::MultiSelection);
    setExpandsOnDoubleClick (false);
    setVerticalScrollMode (QAbstractItemView::ScrollPerItem);
    header ()->setStretchLastSection (true);
    connect (verticalScrollBar (), &QScrollBar::valueChanged, this,
             [this] { if (!held) tree_notify (rec, MQ_LIST_SCROLLED, mq_tree_top (rec)); });
    connect (this, &QTreeWidget::itemExpanded, this, [this] (QTreeWidgetItem *it) { tree_notify (rec, MQ_TREE_OPENED, tree_row (it)); });
    connect (this, &QTreeWidget::itemCollapsed, this, [this] (QTreeWidgetItem *it) { tree_notify (rec, MQ_TREE_CLOSED, tree_row (it)); });
  }
  int row_at (const QPoint &p)
  {
    return tree_row (itemAt (QPoint (qBound (0, p.x (), viewport ()->width () - 1), p.y ())));
  }
  /* the open / close arrow, left of the item's own rect */
  QTreeWidgetItem *arrow_at (const QPoint &p)
  {
    QTreeWidgetItem *it = itemAt (p);
    if (!it || p.x () >= visualItemRect (it).left ()) return nullptr;
    if (p.x () < visualItemRect (it).left () - indentation ()) return nullptr;
    return it->childIndicatorPolicy () == QTreeWidgetItem::ShowIndicator || it->childCount () ? it : nullptr;
  }
protected:
  void mousePressEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton) { e->ignore (); return; }
    focus_toolkit_window (this);
    if (QTreeWidgetItem *it = arrow_at (e->position ().toPoint ())) {
      it->setExpanded (!it->isExpanded ());   /* reported; the toolkit decides */
      return;
    }
    held = true;
    last = row_at (e->position ().toPoint ());
    tree_notify (rec, MQ_LIST_PRESSED | list_mods (e), last);
  }
  void mouseMoveEvent (QMouseEvent *e) override
  {
    if (!held) return;
    QPoint p = e->position ().toPoint ();
    int r = row_at (QPoint (p.x (), qBound (0, p.y (), viewport ()->height () - 1)));
    if (r != last && r >= 0) { last = r; tree_notify (rec, MQ_LIST_DRAGGED, r); }
  }
  void mouseReleaseEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton || !held) return;
    held = false;
    tree_notify (rec, MQ_LIST_RELEASED, last);
    tree_notify (rec, MQ_LIST_SCROLLED, mq_tree_top (rec));
  }
  void mouseDoubleClickEvent (QMouseEvent *e) override
  {
    if (e->button () != Qt::LeftButton) return;
    if (arrow_at (e->position ().toPoint ())) { mousePressEvent (e); return; }
    held = true;
    last = row_at (e->position ().toPoint ());
    tree_notify (rec, MQ_LIST_PRESSED | list_mods (e), last);
    if (last >= 0) tree_notify (rec, MQ_LIST_ACTIVATED, last);
  }
};

void tree_apply (QTreeWidgetItem *it, const QFont &base, int flags)
{
  QFont f = base;
  f.setBold (flags & MQ_ITEM_BOLD);
  f.setItalic (flags & MQ_ITEM_ITALIC);
  it->setFont (0, f);
  Qt::ItemFlags f2 = Qt::ItemIsSelectable;
  if (!(flags & MQ_ITEM_DISABLED)) f2 |= Qt::ItemIsEnabled;
  it->setFlags (f2);
  it->setChildIndicatorPolicy (flags & MQ_TREE_CHILDREN ? QTreeWidgetItem::ShowIndicator
                                                        : QTreeWidgetItem::DontShowIndicatorWhenChildless);
  it->setSelected (flags & MQ_ITEM_SELECTED);
}

}  // namespace

extern "C" {

MqTree *mq_tree_new (Display *, Window parent)
{
  mq_ensure_app ();
  QWidget *pw = mq_window_qwidget (parent);
  if (!pw) return nullptr;
  auto *t = new MqTree;
  t->parent = parent;
  t->w = new Tree (t, pw);
  t->w->hide ();
  return t;
}

void mq_tree_destroy (MqTree *t)
{
  if (!t) return;
  t->quiet = true;
  if (t->w) delete t->w.data ();
  delete t;
}

Window mq_tree_parent (MqTree *t) { return t ? t->parent : None; }

void mq_tree_set_notify (MqTree *t, MqTreeNotify notify, void *data)
{
  if (!t) return;
  t->notify = notify;
  t->data = data;
}

void mq_tree_set_geometry (MqTree *t, int x, int y, int width, int height)
{
  if (!t || !t->w) return;
  QRect g (x, y, qMax (1, width), qMax (1, height));
  if (g == t->geometry) return;
  t->geometry = g;
  t->quiet = true;
  t->w->setGeometry (g);
  t->quiet = false;
}

void mq_tree_set_visible (MqTree *t, int visible)
{
  if (!t || !t->w || !t->w->isHidden () == !!visible) return;
  t->w->setVisible (visible);
  if (visible) t->w->raise ();
}

void mq_tree_set_name (MqTree *t, const char *name)
{
  if (t && t->w) t->w->setObjectName (QString::fromUtf8 (name ? name : ""));
}

void mq_tree_set_enabled (MqTree *t, int enabled)
{
  if (t && t->w) t->w->setEnabled (enabled);
}

void mq_tree_set_font_size (MqTree *t, int pixels)
{
  if (!t || !t->w) return;
  QFont f = QApplication::font (t->w);
  if (pixels > 0) f.setPixelSize (pixels);
  if (f == t->w->font ()) return;
  t->w->setFont (f);
  for (int i = 0; i < t->rows.size (); i++) tree_apply (t->rows[i], f, t->flags[i]);
}

void mq_tree_set_colors (MqTree *t, long text, long background)
{
  if (!t || !t->w) return;
  QPalette p = QApplication::palette (t->w);
  if (text >= 0) p.setColor (QPalette::Text, QColor ((text >> 16) & 0xff, (text >> 8) & 0xff, text & 0xff));
  if (background >= 0) p.setColor (QPalette::Base, QColor ((background >> 16) & 0xff, (background >> 8) & 0xff, background & 0xff));
  if (p != t->w->palette ()) t->w->setPalette (p);
}

void mq_tree_set_items (MqTree *t, const MqTreeItem *items, int n)
{
  if (!t || !t->w) return;
  QTreeWidget *w = t->w;
  t->quiet = true;
  bool same = n == t->rows.size ();
  for (int i = 0; same && i < n; i++)
    if (items[i].depth != t->depths[i] || QByteArray (items[i].text ? items[i].text : "") != t->texts[i]) same = false;
  QFont base = w->font ();
  if (!same) {
    /* a new shape: built again, the top row kept */
    int top = mq_tree_top (t);
    w->clear ();
    t->rows.resize (n);
    t->texts.resize (n);
    t->depths.resize (n);
    t->flags.resize (n);
    t->icons.resize (n);
    QVector<QTreeWidgetItem *> parents;
    for (int i = 0; i < n; i++) {
      int d = qMax (0, qMin (items[i].depth, (int) parents.size ()));
      parents.resize (d);
      QTreeWidgetItem *it = d ? new QTreeWidgetItem (parents.last ()) : new QTreeWidgetItem (w);
      it->setData (0, Qt::UserRole, i);
      t->texts[i] = QByteArray (items[i].text ? items[i].text : "");
      t->depths[i] = items[i].depth;
      it->setText (0, QString::fromUtf8 (t->texts[i]));
      t->rows[i] = it;
      t->flags[i] = -1;
      t->icons[i] = nullptr;
      parents.append (it);
    }
    if (top >= 0 && top < n) mq_tree_set_top (t, top);
  }
  for (int i = 0; i < n; i++) {
    QTreeWidgetItem *it = t->rows[i];
    if (items[i].flags != t->flags[i]) {
      t->flags[i] = items[i].flags;
      tree_apply (it, base, items[i].flags);
    }
    bool open = items[i].flags & MQ_TREE_OPEN;
    if (it->isExpanded () != open) it->setExpanded (open);
    if (items[i].icon != t->icons[i]) {
      t->icons[i] = items[i].icon;
      if (items[i].icon && items[i].icon_width > 0 && items[i].icon_height > 0) {
        QImage img ((const uchar *) items[i].icon, items[i].icon_width, items[i].icon_height, QImage::Format_ARGB32);
        it->setIcon (0, QIcon (QPixmap::fromImage (img.copy ())));
        if (w->iconSize ().height () < items[i].icon_height || w->iconSize ().width () < items[i].icon_width)
          w->setIconSize (QSize (qMax (w->iconSize ().width (), items[i].icon_width),
                                 qMax (w->iconSize ().height (), items[i].icon_height)));
      } else
        it->setIcon (0, QIcon ());
    }
  }
  t->quiet = false;
}

void mq_tree_set_top (MqTree *t, int row)
{
  if (!t || !t->w || row < 0 || row >= t->rows.size () || row == mq_tree_top (t)) return;
  bool q = t->quiet;
  t->quiet = true;
  t->w->scrollToItem (t->rows[row], QAbstractItemView::PositionAtTop);
  t->quiet = q;
}

int mq_tree_top (MqTree *t)
{
  if (!t || !t->w || t->rows.isEmpty ()) return 0;
  int r = tree_row (t->w->itemAt (QPoint (1, 1)));
  return r >= 0 ? r : 0;
}

}  // extern "C"

QWidget *mq_tree_qwidget (MqTree *t) { return t ? t->w.data () : nullptr; }
