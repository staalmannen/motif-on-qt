/* Qt's own dialogs for toolkits that run on motif-on-qt's Xlib (FOX,
 * FLTK ...): they draw their widgets themselves, but their file dialogs
 * can be Qt's, with the desktop's look and its native dialog where the
 * platform has one. A plain C interface, so a toolkit's replacement
 * source needs no Qt headers. */
#ifndef MQ_DIALOGS_H
#define MQ_DIALOGS_H

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
  MQ_FILE_OPEN = 0,           /* one existing file */
  MQ_FILE_OPEN_MANY = 1,      /* one or more existing files */
  MQ_FILE_SAVE = 2,           /* a file name to write */
  MQ_FILE_DIRECTORY = 3,      /* an existing directory */
  MQ_FILE_ANY = 4,            /* one file, existing or new, to open */
  MQ_FILE_MODE_MASK = 0xff,
  MQ_FILE_CONFIRM_OVERWRITE = 0x100,   /* save: ask before replacing a file */
  MQ_FILE_SHOW_HIDDEN = 0x200          /* list dot files */
};

/* Runs a modal Qt file dialog over the window parent (None: the active
 * window). start is a directory, or a file to preselect (in its
 * directory). filters are Qt name filters separated by ";;", for example
 * "Images (*.png *.jpg);;All Files (*)", or NULL; *filter, if filter is
 * not NULL, is the index of the one selected at start, and on return the
 * one the user chose.
 *
 * Returns the chosen paths in UTF-8, each ended by '\0', with one more
 * '\0' after the last; NULL if the user cancelled. Free it with free(). */
char *mq_file_dialog (Display *dpy, Window parent, int mode, const char *title,
                      const char *start, const char *filters, int *filter);

/* The accept button's text for the next mq_file_dialog only (NULL: Qt's
 * "Open" or "Save"), in UTF-8 */
void mq_file_dialog_accept_label (const char *label);

/* Whether toolkits should use these dialogs: 1 unless the environment
 * asks for the toolkits' own (MOTIFQT_TOOLKIT_DIALOGS=1) */
int mq_use_qt_dialogs (void);

#ifdef __cplusplus
}
#endif

#endif
