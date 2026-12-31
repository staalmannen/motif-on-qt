/* Qt widgets inside a toolkit's X windows (include/mq_widgets.h) */
#include "private.h"
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPointer>
#include <QRegularExpressionValidator>
#include <cstdlib>
#include <cstring>
#include "mq_widgets.h"

QWidget *mq_window_qwidget (Window win);
void mq_queue_xevent (const XEvent &e);
extern "C" void mq_window_child_focus (QWidget *top, bool in);

extern "C" Atom mq_widget_message_atom (Display *dpy)
{
  static Atom a = None;
  if (a == None) a = XInternAtom (dpy ? dpy : mq_display, "_MOTIF_ON_QT_WIDGET", False);
  return a;
}

namespace {

class Edit;

}

struct MqLineEdit {
  QPointer<Edit> w;
  Window parent = None;
  long id = 0;
  int flags = 0;
  bool quiet = false;   /* a change or focus move the toolkit asked for */
  QRect geometry, clip;
  MqWidgetNotify notify = nullptr;
  void *notify_data = nullptr;
};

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

class Edit : public QLineEdit {
public:
  MqLineEdit *rec;
  Edit (MqLineEdit *r, QWidget *parent) : QLineEdit (parent), rec (r)
  {
    connect (this, &QLineEdit::textEdited, this, [this] { if (!rec->quiet) notify (rec, MQ_EDIT_CHANGED); });
  }
protected:
  /* Tab moves the toolkit's focus: the key goes on to the X window */
  bool event (QEvent *e) override
  {
    if (e->type () == MQ_QKeyPress || e->type () == MQ_QKeyRelease) {
      int k = static_cast<QKeyEvent *> (e)->key ();
      if (k == Qt::Key_Tab || k == Qt::Key_Backtab) { e->ignore (); return false; }
    }
    return QLineEdit::event (e);
  }
  bool focusNextPrevChild (bool) override { return false; }
  void focusInEvent (QFocusEvent *e) override
  {
    QLineEdit::focusInEvent (e);
    if (e->reason () == Qt::ActiveWindowFocusReason) mq_window_child_focus (window (), true);
    if (!rec->quiet && e->reason () != Qt::ActiveWindowFocusReason) notify (rec, MQ_EDIT_FOCUS_IN);
  }
  void focusOutEvent (QFocusEvent *e) override
  {
    QLineEdit::focusOutEvent (e);
    if (e->reason () == Qt::ActiveWindowFocusReason) mq_window_child_focus (window (), false);
    if (!rec->quiet && e->reason () != Qt::ActiveWindowFocusReason && e->reason () != Qt::PopupFocusReason)
      notify (rec, MQ_EDIT_FOCUS_OUT);
  }
};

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

MqLineEdit *mq_line_edit_new (Display *, Window parent)
{
  mq_ensure_app ();
  QWidget *pw = mq_window_qwidget (parent);
  if (!pw) return nullptr;
  static long next_id = 1;
  auto *e = new MqLineEdit;
  e->parent = parent;
  e->id = next_id++;
  e->w = new Edit (e, pw);
  e->w->hide ();
  return e;
}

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
  if (!e || !e->w || e->w->isVisible () == !!visible) return;
  if (!visible && e->w->hasFocus ()) mq_line_edit_unfocus (e);
  e->w->setVisible (visible);
}

void mq_line_edit_set_flags (MqLineEdit *e, int flags)
{
  if (!e || !e->w || flags == e->flags) return;
  int was = e->flags;
  e->flags = flags;
  Edit *w = e->w;
  w->setReadOnly (flags & MQ_EDIT_READONLY);
  w->setEchoMode (flags & MQ_EDIT_PASSWORD ? QLineEdit::Password : QLineEdit::Normal);
  w->setEnabled (!(flags & MQ_EDIT_DISABLED));
  w->setFrame (!(flags & MQ_EDIT_NO_FRAME));
  w->setAlignment ((flags & MQ_EDIT_RIGHT ? Qt::AlignRight : flags & MQ_EDIT_CENTER ? Qt::AlignHCenter : Qt::AlignLeft)
                   | Qt::AlignVCenter);
  if ((was ^ flags) & MQ_EDIT_MONOSPACE) {
    QFont f = flags & MQ_EDIT_MONOSPACE ? QFontDatabase::systemFont (QFontDatabase::FixedFont) : QApplication::font (w);
    if (w->font ().pixelSize () > 0) f.setPixelSize (w->font ().pixelSize ());
    w->setFont (f);
  }
  if ((was ^ flags) & (MQ_EDIT_INTEGER | MQ_EDIT_FLOAT)) {
    delete w->validator ();
    if (flags & MQ_EDIT_INTEGER)
      w->setValidator (new QRegularExpressionValidator (QRegularExpression (QStringLiteral ("[+-]?(0[xX][0-9a-fA-F]*|[0-9]*)")), w));
    else if (flags & MQ_EDIT_FLOAT)
      w->setValidator (new QRegularExpressionValidator (
        QRegularExpression (QStringLiteral ("[+-]?[0-9]*\\.?[0-9]*([eE][+-]?[0-9]*)?")), w));
    else
      w->setValidator (nullptr);
  }
}

void mq_line_edit_set_max_length (MqLineEdit *e, int chars)
{
  if (e && e->w) e->w->setMaxLength (chars > 0 ? chars : 32767);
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
  if (t == e->w->text ()) return;
  e->quiet = true;
  e->w->setText (t);
  e->quiet = false;
}

char *mq_line_edit_text (MqLineEdit *e)
{
  QByteArray u = e && e->w ? e->w->text ().toUtf8 () : QByteArray ();
  return strdup (u.constData ());
}

void mq_line_edit_set_selection (MqLineEdit *e, int cursor, int anchor)
{
  if (!e || !e->w) return;
  QString t = e->w->text ();
  int c = to_qpos (t, cursor), a = to_qpos (t, anchor);
  if (c == a) { e->w->deselect (); e->w->setCursorPosition (c); return; }
  /* setSelection (start, length): the cursor ends at start + length */
  e->w->setSelection (a, c - a);
}

void mq_line_edit_selection (MqLineEdit *e, int *cursor, int *anchor)
{
  int c = 0, a = 0;
  if (e && e->w) {
    QString t = e->w->text ();
    int qc = e->w->cursorPosition (), qa = qc;
    if (e->w->hasSelectedText ()) {
      int s = e->w->selectionStart (), n = e->w->selectionLength ();
      qa = qc == s ? s + n : s;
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
