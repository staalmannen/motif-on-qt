/* Qt's own dialogs for toolkits that run on motif-on-qt's Xlib (FOX,
 * FLTK ...): they draw their widgets themselves, but their file, message,
 * input, colour and font dialogs can be Qt's, with the desktop's look and
 * its native dialog where the platform has one. A plain C interface, so a
 * toolkit's replacement source needs no Qt headers. */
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

/* A message box: text, an icon by kind, and buttons given in the order
 * they are shown, left to right (labels may mark a mnemonic with '&');
 * default_button is the one Return presses (-1: none). Returns the index
 * of the button pressed, or -1 if the box was closed or escaped without
 * one. */
enum {
  MQ_MESSAGE_PLAIN = 0,
  MQ_MESSAGE_INFORMATION = 1,
  MQ_MESSAGE_WARNING = 2,
  MQ_MESSAGE_ERROR = 3,
  MQ_MESSAGE_QUESTION = 4
};
int mq_message_box (Display *dpy, Window parent, int kind, const char *title,
                    const char *text, const char *const *buttons, int n_buttons,
                    int default_button);

/* The same box, not waiting: mq_message_box_result is -2 while it is
 * open, then what mq_message_box returns; mq_message_box_close takes it
 * down (if still shown) and frees it. */
typedef struct MqMessageBoxOpen MqMessageBoxOpen;
MqMessageBoxOpen *mq_message_box_open (Display *dpy, Window parent, int kind, const char *title,
                                       const char *text, const char *const *buttons,
                                       int n_buttons, int default_button);
int mq_message_box_result (MqMessageBoxOpen *box);
void mq_message_box_close (MqMessageBoxOpen *box);

/* A line of text: label above the entry, initial text in it. Returns the
 * text (free() it), or NULL if cancelled. */
enum { MQ_INPUT_PASSWORD = 1 };
char *mq_input_dialog (Display *dpy, Window parent, const char *title,
                       const char *label, const char *initial, int flags);

/* Qt's colour dialog, starting at rgba[0..3] (0..255 each), which it sets
 * on OK; alpha shown with MQ_COLOR_ALPHA. Returns 1, or 0 if cancelled. */
enum { MQ_COLOR_ALPHA = 1 };
int mq_color_dialog (Display *dpy, Window parent, const char *title,
                     unsigned char rgba[4], int flags);

/* Qt's font dialog, starting at and setting *font. Returns 1, or 0 if
 * cancelled. */
typedef struct {
  char family[128];     /* UTF-8 */
  int points_x10;       /* size in tenths of a point */
  int weight;           /* 100 (thin) .. 400 (normal) .. 700 (bold) .. 900 */
  int italic;           /* 0 upright, 1 italic, 2 oblique */
  int fixed_only;       /* in: list only monospaced fonts */
} MqFontChoice;
int mq_font_dialog (Display *dpy, Window parent, const char *title, MqFontChoice *font);

#ifdef __cplusplus
}
#endif

#endif
