/* Qt widgets inside a toolkit's X windows, for toolkits that run on
 * motif-on-qt's Xlib and draw their own widgets otherwise (FLTK, FOX ...).
 * The toolkit keeps its widget object, its data and its callbacks; the Qt
 * widget does the drawing and the editing, with the desktop's look,
 * clipboard and input methods. A plain C interface, so a toolkit's
 * replacement source needs no Qt headers.
 *
 * What happens in the Qt widget comes back as ClientMessage events on the
 * X window it lives in, in the X event queue among the other events:
 * message_type mq_widget_message_atom (dpy), format 32, data.l[0] the
 * widget's id (mq_line_edit_id), data.l[1] what happened (MQ_EDIT_*). A
 * toolkit reads them in its own loop (FLTK: Fl::add_system_handler).
 *
 * Keys the Qt widget has no use for (Tab, Return, Escape, Up and Down,
 * function keys, shortcuts) go on to the X window as key presses, so the
 * toolkit's focus moves, default buttons and shortcuts work as before.
 * While a Qt widget inside has the focus, the X window keeps it: the
 * toolkit sees no FocusOut. */
#ifndef MQ_WIDGETS_H
#define MQ_WIDGETS_H

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

Atom mq_widget_message_atom (Display *dpy);

/* notifications (data.l[1]) */
enum {
  MQ_EDIT_CHANGED = 1,   /* the user changed the text */
  MQ_EDIT_FOCUS_IN = 2,  /* the user gave it the focus (a click) */
  MQ_EDIT_FOCUS_OUT = 3, /* it lost the focus to another Qt widget or window */
  MQ_EDIT_CURSOR = 4     /* the user moved the cursor or selection (MQ_EDIT_REPORT_CURSOR) */
};

/* flags */
enum {
  MQ_EDIT_READONLY = 1 << 0,
  MQ_EDIT_PASSWORD = 1 << 1,   /* shows bullets */
  MQ_EDIT_DISABLED = 1 << 2,
  MQ_EDIT_NO_FRAME = 1 << 3,   /* the toolkit draws the frame */
  MQ_EDIT_MONOSPACE = 1 << 4,  /* the desktop's fixed-width font */
  MQ_EDIT_INTEGER = 1 << 5,    /* only what can start an integer (0x hex too) */
  MQ_EDIT_FLOAT = 1 << 6,      /* only what can start a floating point number */
  MQ_EDIT_RIGHT = 1 << 7,      /* right-aligned text */
  MQ_EDIT_CENTER = 1 << 8,
  MQ_EDIT_WRAP = 1 << 9,       /* multi-line: wrap at the width */
  MQ_EDIT_TABS = 1 << 10,      /* multi-line: Tab types a tab (Shift/Ctrl+Tab go on) */
  MQ_EDIT_REPORT_CURSOR = 1 << 11, /* send MQ_EDIT_CURSOR too */
  MQ_EDIT_NO_VSCROLL = 1 << 12,    /* multi-line: no vertical scroll bar */
  MQ_EDIT_NO_HSCROLL = 1 << 13     /* multi-line: no horizontal scroll bar */
};

typedef struct MqLineEdit MqLineEdit;

/* A single-line text field in the X window parent (hidden until shown).
 * Coordinates are parent's. */
MqLineEdit *mq_line_edit_new (Display *dpy, Window parent);
/* A multi-line plain text field (Return types a new line; scroll bars as
 * needed); the other functions work on both, but for the line edit's
 * flags (password, validators, alignment) and maximum length */
MqLineEdit *mq_text_edit_new (Display *dpy, Window parent);
void mq_line_edit_destroy (MqLineEdit *e);
long mq_line_edit_id (MqLineEdit *e);
Window mq_line_edit_parent (MqLineEdit *e);

void mq_line_edit_set_geometry (MqLineEdit *e, int x, int y, int width, int height);
/* the part of it that may show (parent's coordinates), for a field partly
 * scrolled out of view; width 0 for all of it */
void mq_line_edit_set_clip (MqLineEdit *e, int x, int y, int width, int height);
void mq_line_edit_set_visible (MqLineEdit *e, int visible);
void mq_line_edit_set_flags (MqLineEdit *e, int flags);
void mq_line_edit_set_max_length (MqLineEdit *e, int chars);   /* 0: no limit */
/* the font's pixel size (0: the desktop's) */
void mq_line_edit_set_font_size (MqLineEdit *e, int pixels);
/* colours as 0xRRGGBB; -1 keeps the desktop's */
void mq_line_edit_set_colors (MqLineEdit *e, long text, long background);

/* the text, UTF-8; setting it sends no MQ_EDIT_CHANGED */
void mq_line_edit_set_text (MqLineEdit *e, const char *utf8);
char *mq_line_edit_text (MqLineEdit *e);   /* free() it */
/* the cursor and the selection's other end, in bytes of the UTF-8 text */
void mq_line_edit_set_selection (MqLineEdit *e, int cursor, int anchor);
void mq_line_edit_selection (MqLineEdit *e, int *cursor, int *anchor);

/* Instead of ClientMessages: notify (e, what, data) is called with what
 * would be data.l[1], for toolkits whose loop drops ClientMessages it does
 * not know (FOX). It runs inside the Xlib call that let Qt run (XPending,
 * XNextEvent ...): note what happened and act on it from the toolkit's
 * own loop (an idle task), not there. */
typedef void (*MqWidgetNotify) (MqLineEdit *e, int what, void *data);
void mq_line_edit_set_notify (MqLineEdit *e, MqWidgetNotify notify, void *data);

/* keyboard focus to the field, or back to its X window */
void mq_line_edit_focus (MqLineEdit *e);
void mq_line_edit_unfocus (MqLineEdit *e);
int mq_line_edit_has_focus (MqLineEdit *e);

#ifdef __cplusplus
}
#endif

#endif
