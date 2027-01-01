/* Qt's file dialog for toolkits on our Xlib (include/mq_dialogs.h) */
#include "private.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QInputDialog>
#include <QLineEdit>
#include <QColorDialog>
#include <QFontDialog>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QFileInfo>
#include <QDir>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include "mq_dialogs.h"
#include <QPointer>
#include <memory>

/* Dialogs live on the heap, parented to the program's window: a program
 * that exits while one is open (exit() from a callback or timer) has its
 * windows deleted at exit, children included, which a dialog on the stack
 * must not be. Deleted after exec unless that already happened. */
template <class D> struct Owned {
  QPointer<D> p;
  explicit Owned (D *d) : p (d) {}
  ~Owned () { delete p.data (); }
  D *operator-> () const { return p.data (); }
  D &operator* () const { return *p; }
};

QWidget *mq_window_qwidget (Window win);
extern "C" void mq_xwindows_exit_late ();

static QString s_accept_label;

extern "C" void mq_file_dialog_accept_label (const char *label)
{
  s_accept_label = label ? QString::fromUtf8 (label) : QString ();
}

static QWidget *dialog_owner (Window parent)
{
  QWidget *owner = parent ? mq_window_qwidget (parent) : nullptr;
  if (owner) owner = owner->window ();
  if (!owner) owner = QApplication::activeWindow ();
  return owner;
}

extern "C" char *mq_file_dialog (Display *, Window parent, int mode, const char *title,
                                 const char *start, const char *filters, int *filter)
{
  QWidget *owner = dialog_owner (parent);
  Owned<QFileDialog> dp (new QFileDialog (owner, title ? QString::fromUtf8 (title) : QString ()));
  QFileDialog &d = *dp;
  switch (mode & MQ_FILE_MODE_MASK) {
  case MQ_FILE_OPEN_MANY: d.setFileMode (QFileDialog::ExistingFiles); break;
  case MQ_FILE_SAVE: d.setFileMode (QFileDialog::AnyFile); d.setAcceptMode (QFileDialog::AcceptSave); break;
  case MQ_FILE_ANY: d.setFileMode (QFileDialog::AnyFile); break;
  case MQ_FILE_DIRECTORY: d.setFileMode (QFileDialog::Directory); d.setOption (QFileDialog::ShowDirsOnly); break;
  default: d.setFileMode (QFileDialog::ExistingFile); break;
  }
  /* the toolkits' own dialogs never asked; programs ask themselves */
  if (!s_accept_label.isEmpty ()) {
    d.setLabelText (QFileDialog::Accept, s_accept_label);
    s_accept_label.clear ();
  }
  if (!(mode & MQ_FILE_CONFIRM_OVERWRITE)) d.setOption (QFileDialog::DontConfirmOverwrite);
  if (mode & MQ_FILE_SHOW_HIDDEN) d.setFilter (d.filter () | QDir::Hidden);

  QStringList names;
  if (filters && *filters) names = QString::fromUtf8 (filters).split (QStringLiteral (";;"), Qt::SkipEmptyParts);
  if (!names.isEmpty ()) {
    d.setNameFilters (names);
    if (filter && *filter >= 0 && *filter < names.size ()) d.selectNameFilter (names[*filter]);
  }

  QString s = start ? QString::fromLocal8Bit (start) : QString ();
  QFileInfo fi (s);
  if (s.isEmpty ()) d.setDirectory (QDir::currentPath ());
  else if (fi.isDir ()) d.setDirectory (fi.absoluteFilePath ());
  else {
    d.setDirectory (fi.absolutePath ());
    if (!fi.fileName ().isEmpty ()) d.selectFile (fi.fileName ());
  }

  int accepted = d.exec () == QDialog::Accepted;
  mq_xwindows_exit_late ();
  if (!accepted) return nullptr;
  QStringList files = d.selectedFiles ();
  if (files.isEmpty ()) return nullptr;
  if (filter && !names.isEmpty ()) *filter = qMax (0, (int) names.indexOf (d.selectedNameFilter ()));

  /* paths as the C library spells them (the toolkits open them with it) */
  QByteArray out;
  for (const QString &f : files) {
    out += QFile::encodeName (QDir::toNativeSeparators (f));
    out += '\0';
  }
  out += '\0';
  char *r = (char *) malloc (out.size ());
  if (r) memcpy (r, out.constData (), out.size ());
  return r;
}


/* a QMessageBox whose Escape closes it without a button, as the toolkits'
 * boxes tell "escaped" apart from their buttons */
namespace {
class MqMessageBox : public QMessageBox {
public:
  using QMessageBox::QMessageBox;
  bool escaped = false;
protected:
  void keyPressEvent (QKeyEvent *e) override
  {
    if (e->key () == Qt::Key_Escape && e->modifiers () == Qt::NoModifier) { escaped = true; done (-1); return; }
    QMessageBox::keyPressEvent (e);
  }
};
}

static QList<QPushButton *> message_box_setup (MqMessageBox &box, int kind, const char *title,
                                               const char *text, const char *const *buttons,
                                               int n_buttons, int default_button)
{
  static const QMessageBox::Icon icons[] = { QMessageBox::NoIcon, QMessageBox::Information,
                                             QMessageBox::Warning, QMessageBox::Critical,
                                             QMessageBox::Question };
  box.setIcon (kind >= 0 && kind <= 4 ? icons[kind] : QMessageBox::NoIcon);
  if (title) box.setWindowTitle (QString::fromUtf8 (title));
  box.setText (text ? QString::fromUtf8 (text) : QString ());
  /* the toolkits' texts are plain, line breaks included */
  box.setTextFormat (Qt::PlainText);
  QList<QPushButton *> made;
  for (int i = 0; i < n_buttons; i++) {
    /* ActionRole for all: shown in the order given */
    QPushButton *b = box.addButton (QString::fromUtf8 (buttons[i] ? buttons[i] : ""), QMessageBox::ActionRole);
    made << b;
  }
  if (made.isEmpty ()) made << box.addButton (QMessageBox::Ok);
  if (default_button >= 0 && default_button < made.size ()) box.setDefaultButton (made[default_button]);
  return made;
}

extern "C" int mq_message_box (Display *, Window parent, int kind, const char *title,
                               const char *text, const char *const *buttons, int n_buttons,
                               int default_button)
{
  Owned<MqMessageBox> bp (new MqMessageBox (dialog_owner (parent)));
  MqMessageBox &box = *bp;
  QList<QPushButton *> made = message_box_setup (box, kind, title, text, buttons, n_buttons, default_button);
  box.exec ();
  mq_xwindows_exit_late ();
  if (box.escaped) return -1;
  return (int) made.indexOf (qobject_cast<QPushButton *> (box.clickedButton ()));
}

/* a message box that does not wait: the toolkit polls its result */
struct MqMessageBoxOpen {
  QPointer<MqMessageBox> box;
  QList<QPushButton *> made;
  int result = -2;
};

extern "C" MqMessageBoxOpen *mq_message_box_open (Display *, Window parent, int kind, const char *title,
                                                  const char *text, const char *const *buttons,
                                                  int n_buttons, int default_button)
{
  MqMessageBoxOpen *o = new MqMessageBoxOpen;
  MqMessageBox *box = new MqMessageBox (dialog_owner (parent));
  o->box = box;
  o->made = message_box_setup (*box, kind, title, text, buttons, n_buttons, default_button);
  box->setModal (false);
  QObject::connect (box, &QDialog::finished, box, [o, box] (int) {
    if (box->escaped || !box->clickedButton ()) o->result = -1;
    else o->result = (int) o->made.indexOf (qobject_cast<QPushButton *> (box->clickedButton ()));
  });
  box->show ();
  return o;
}

extern "C" int mq_message_box_result (MqMessageBoxOpen *o)
{
  if (!o) return -1;
  if (o->result == -2 && !o->box) o->result = -1;
  return o->result;
}

extern "C" void mq_message_box_close (MqMessageBoxOpen *o)
{
  if (!o) return;
  if (o->box) {
    QObject::disconnect (o->box, nullptr, nullptr, nullptr);
    delete o->box.data ();
  }
  delete o;
}

extern "C" char *mq_input_dialog (Display *, Window parent, const char *title,
                                  const char *label, const char *initial, int flags)
{
  Owned<QInputDialog> dp (new QInputDialog (dialog_owner (parent)));
  QInputDialog &d = *dp;
  if (title) d.setWindowTitle (QString::fromUtf8 (title));
  d.setLabelText (label ? QString::fromUtf8 (label) : QString ());
  d.setInputMode (QInputDialog::TextInput);
  d.setTextEchoMode ((flags & MQ_INPUT_PASSWORD) ? QLineEdit::Password : QLineEdit::Normal);
  d.setTextValue (initial ? QString::fromUtf8 (initial) : QString ());
  int ok = d.exec () == QDialog::Accepted;
  mq_xwindows_exit_late ();
  return ok ? strdup (d.textValue ().toUtf8 ().constData ()) : nullptr;
}

extern "C" int mq_color_dialog (Display *, Window parent, const char *title,
                                unsigned char rgba[4], int flags)
{
  Owned<QColorDialog> dp (new QColorDialog (QColor (rgba[0], rgba[1], rgba[2], rgba[3]), dialog_owner (parent)));
  QColorDialog &d = *dp;
  if (title) d.setWindowTitle (QString::fromUtf8 (title));
  d.setOption (QColorDialog::ShowAlphaChannel, flags & MQ_COLOR_ALPHA);
  int ok = d.exec () == QDialog::Accepted;
  mq_xwindows_exit_late ();
  if (!ok) return 0;
  QColor c = d.selectedColor ();
  rgba[0] = c.red (); rgba[1] = c.green (); rgba[2] = c.blue ();
  if (flags & MQ_COLOR_ALPHA) rgba[3] = c.alpha ();
  return 1;
}

/* the CSS-like 100..900 weights to Qt's, and back */
extern "C" int mq_font_dialog (Display *, Window parent, const char *title, MqFontChoice *f)
{
  QFont start (QString::fromUtf8 (f->family));
  if (f->points_x10 > 0) start.setPointSizeF (f->points_x10 / 10.0);
  if (f->weight > 0) start.setWeight (QFont::Weight (qBound (1, f->weight, 1000)));
  start.setStyle (f->italic == 1 ? QFont::StyleItalic : f->italic == 2 ? QFont::StyleOblique : QFont::StyleNormal);
  Owned<QFontDialog> dp (new QFontDialog (start, dialog_owner (parent)));
  QFontDialog &d = *dp;
  if (title) d.setWindowTitle (QString::fromUtf8 (title));
  if (f->fixed_only) d.setOption (QFontDialog::MonospacedFonts);
  int ok = d.exec () == QDialog::Accepted;
  mq_xwindows_exit_late ();
  if (!ok) return 0;
  QFont r = d.selectedFont ();
  QByteArray fam = r.family ().toUtf8 ();
  snprintf (f->family, sizeof f->family, "%s", fam.constData ());
  f->points_x10 = qRound (r.pointSizeF () * 10);
  f->weight = r.weight ();
  f->italic = r.style () == QFont::StyleItalic ? 1 : r.style () == QFont::StyleOblique ? 2 : 0;
  return 1;
}
