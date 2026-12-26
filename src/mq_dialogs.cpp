/* Qt's file dialog for toolkits on our Xlib (include/mq_dialogs.h) */
#include "private.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <cstdlib>
#include <cstring>
#include "mq_dialogs.h"

QWidget *mq_window_qwidget (Window win);
extern "C" void mq_xwindows_exit_late ();

static QString s_accept_label;

extern "C" void mq_file_dialog_accept_label (const char *label)
{
  s_accept_label = label ? QString::fromUtf8 (label) : QString ();
}

extern "C" char *mq_file_dialog (Display *, Window parent, int mode, const char *title,
                                 const char *start, const char *filters, int *filter)
{
  QWidget *owner = parent ? mq_window_qwidget (parent) : nullptr;
  if (owner) owner = owner->window ();
  if (!owner) owner = QApplication::activeWindow ();

  QFileDialog d (owner, title ? QString::fromUtf8 (title) : QString ());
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

extern "C" int mq_use_qt_dialogs (void)
{
  const char *e = getenv ("MOTIFQT_TOOLKIT_DIALOGS");
  return !(e && *e && strcmp (e, "0") != 0);
}
