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
  MQ_EDIT_NO_HSCROLL = 1 << 13,    /* multi-line: no horizontal scroll bar */
  MQ_EDIT_TOOLKIT_MENU = 1 << 14   /* no Qt context menu: the right button
                                    * goes to the X window (the toolkit's menu) */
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

/* A Qt list view inside an X window, for a toolkit's list boxes. The
 * toolkit keeps the lines and their selection, and gives them to the list
 * whenever they change; the list draws them and reports what the user does
 * with a row (the toolkit then applies its own selection rules and gives
 * the result back). It takes no keyboard focus: keys stay the toolkit's. */
typedef struct MqList MqList;

enum {
  MQ_ITEM_BOLD = 1,
  MQ_ITEM_ITALIC = 1 << 1,
  MQ_ITEM_MONOSPACE = 1 << 2,
  MQ_ITEM_CENTER = 1 << 3,
  MQ_ITEM_RIGHT = 1 << 4,
  MQ_ITEM_UNDERLINE = 1 << 5,
  MQ_ITEM_SEPARATOR = 1 << 6,   /* a line across, no text */
  MQ_ITEM_DISABLED = 1 << 7,    /* shown greyed (not selectable) */
  MQ_ITEM_SELECTED = 1 << 8
};

typedef struct {
  const char *text;   /* UTF-8 */
  int flags;          /* MQ_ITEM_* */
  long color;         /* 0xRRGGBB, or -1 for the style's text colour */
  int scale;          /* font size in percent of the list's (0: 100) */
  const unsigned int *icon;   /* ARGB pixels, or NULL; the same pointer is */
  int icon_width,             /* taken to be the same picture (keep it alive */
      icon_height;            /* while the list may show it) */
} MqListItem;

enum {
  MQ_LIST_PRESSED = 1,    /* button 1 went down on row (-1: below the rows) */
  MQ_LIST_DRAGGED = 2,    /* the pointer, button held, moved onto row */
  MQ_LIST_RELEASED = 3,   /* button 1 went up over row */
  MQ_LIST_ACTIVATED = 4,  /* row was double-clicked */
  MQ_LIST_SCROLLED = 5,   /* the user scrolled: row is the top row now */
  MQ_LIST_WHAT_MASK = 0xff,
  MQ_LIST_SHIFT = 1 << 8, /* or'ed into what: modifiers held at a click */
  MQ_LIST_CTRL = 1 << 9
};

MqList *mq_list_new (Display *dpy, Window parent);
void mq_list_destroy (MqList *l);
Window mq_list_parent (MqList *l);
void mq_list_set_geometry (MqList *l, int x, int y, int width, int height);
void mq_list_set_visible (MqList *l, int visible);
void mq_list_set_enabled (MqList *l, int enabled);
void mq_list_set_name (MqList *l, const char *name);   /* its Qt object name (scripts) */
void mq_list_set_font_size (MqList *l, int pixels);   /* 0: Qt's */
void mq_list_set_colors (MqList *l, long text, long background);   /* -1: Qt's */
/* the lines; the list keeps its scroll position when the count stays */
void mq_list_set_items (MqList *l, const MqListItem *items, int n);
void mq_list_set_top (MqList *l, int row);   /* scrolls row to the top */
int mq_list_top (MqList *l);
/* where row is drawn, in the parent's coordinates; 0 if not in view */
int mq_list_row_rect (MqList *l, int row, int *x, int *y, int *width, int *height);
typedef void (*MqListNotify) (MqList *l, int what, int row, void *data);
void mq_list_set_notify (MqList *l, MqListNotify notify, void *data);

/* ---- a Qt tree view showing a toolkit's tree ----
 * The toolkit gives the rows it shows (children of open items only), in
 * order, each with its depth; Qt reports clicks (MqList's MQ_LIST_*, row
 * being the index in those rows) and the open / close arrows, and the
 * toolkit gives the rows again. */
typedef struct MqTree MqTree;

enum {
  MQ_TREE_OPEN = 1 << 16,       /* an item's children are shown */
  MQ_TREE_CHILDREN = 1 << 17    /* it has children (an arrow) */
};
enum {
  MQ_TREE_OPENED = 6,           /* the user opened row (its arrow) */
  MQ_TREE_CLOSED = 7            /* the user closed row */
};

typedef struct {
  const char *text;   /* UTF-8 */
  int flags;          /* MQ_ITEM_* (BOLD, ITALIC, DISABLED, SELECTED), MQ_TREE_* */
  int depth;          /* 0: top level */
  const unsigned int *icon;   /* ARGB pixels, or NULL (as MqListItem's) */
  int icon_width, icon_height;
} MqTreeItem;

MqTree *mq_tree_new (Display *dpy, Window parent);
void mq_tree_destroy (MqTree *t);
Window mq_tree_parent (MqTree *t);
void mq_tree_set_geometry (MqTree *t, int x, int y, int width, int height);
void mq_tree_set_visible (MqTree *t, int visible);
void mq_tree_set_enabled (MqTree *t, int enabled);
void mq_tree_set_name (MqTree *t, const char *name);
void mq_tree_set_font_size (MqTree *t, int pixels);   /* 0: Qt's */
void mq_tree_set_colors (MqTree *t, long text, long background);   /* -1: Qt's */
void mq_tree_set_items (MqTree *t, const MqTreeItem *items, int n);
void mq_tree_set_top (MqTree *t, int row);
int mq_tree_top (MqTree *t);
typedef void (*MqTreeNotify) (MqTree *t, int what, int row, void *data);
void mq_tree_set_notify (MqTree *t, MqTreeNotify notify, void *data);

/*
 * MqButton: a Qt push button, check box, radio button or combo box in an X
 * window, for a toolkit's buttons and choices. Qt draws it and shows it
 * pressed; the toolkit decides what a click does: mouse events go on to
 * the X window around it as if the toolkit had drawn the button itself,
 * and the checked state is only what mq_button_set_flags says. A combo box
 * opens its own list and reports the entry picked; its other mouse buttons
 * go to the X window. None takes the keyboard focus (MQ_BUTTON_FOCUS shows
 * the toolkit's).
 */
typedef struct MqButton MqButton;
enum {   /* kinds */
  MQ_BUTTON_PUSH,
  MQ_BUTTON_CHOICE,     /* a push button that stays down while checked */
  MQ_BUTTON_CHECK,
  MQ_BUTTON_RADIO,
  MQ_BUTTON_COMBO,
  MQ_BUTTON_ARROW_UP,      /* a small button with an arrow */
  MQ_BUTTON_ARROW_DOWN,
  MQ_BUTTON_SLIDER,        /* a slider: mq_button_set_slider */
  MQ_BUTTON_PROGRESS,      /* a progress bar: mq_button_set_progress */
  MQ_BUTTON_ARROW_LEFT,
  MQ_BUTTON_ARROW_RIGHT,
  MQ_BUTTON_FAST_LEFT,     /* two arrows */
  MQ_BUTTON_FAST_RIGHT,
  MQ_BUTTON_FIELD,         /* a text field that only shows its text, centred */
  MQ_BUTTON_SELECT,        /* a combo box showing its text; the toolkit opens its list: mq_button_popup */
  MQ_BUTTON_SCROLLBAR,     /* a scroll bar: mq_button_set_scrollbar */
  MQ_BUTTON_TAB_TOP,       /* a tab above or below its page; MQ_BUTTON_CHECKED: the current one */
  MQ_BUTTON_TAB_BOTTOM
};
enum {   /* mq_button_set_flags */
  MQ_BUTTON_DOWN = 1 << 0,
  MQ_BUTTON_CHECKED = 1 << 1,
  MQ_BUTTON_DISABLED = 1 << 2,
  MQ_BUTTON_DEFAULT = 1 << 3,
  MQ_BUTTON_FLAT = 1 << 4,       /* no frame until pressed (a pinned menu's) */
  MQ_BUTTON_MENU = 1 << 5,       /* a menu arrow */
  MQ_BUTTON_FOCUS = 1 << 6,      /* the toolkit's keyboard focus is here */
  MQ_BUTTON_BOLD = 1 << 7,
  MQ_BUTTON_NO_LABEL = 1 << 8,   /* combo box: the arrow only */
  MQ_BUTTON_MNEMONIC = 1 << 9,   /* an & in the text underlines the next letter (&& is an &) */
  MQ_BUTTON_NO_ARROWS = 1 << 10,   /* scroll bar: only the groove and the thumb */
  MQ_BUTTON_RIGHT = 1 << 11        /* MQ_BUTTON_SELECT: its text at the right */
};
MqButton *mq_button_new (Display *dpy, Window parent, int kind);
void mq_button_destroy (MqButton *b);
Window mq_button_parent (MqButton *b);   /* None once that window is destroyed */
int mq_button_kind (MqButton *b);
void mq_button_set_geometry (MqButton *b, int x, int y, int width, int height);
void mq_button_set_visible (MqButton *b, int visible);
void mq_button_set_name (MqButton *b, const char *name);   /* its Qt object name (scripts) */
void mq_button_set_flags (MqButton *b, int flags);
int mq_button_flags (MqButton *b);
void mq_button_set_text (MqButton *b, const char *utf8);
int mq_button_text_width (MqButton *b);   /* the width it needs to show its text whole */
/* ARGB pixels (copied), or NULL; mono: drawn in the text colour */
void mq_button_set_image (MqButton *b, const unsigned int *argb, int width, int height, int mono);
void mq_button_set_color (MqButton *b, long text);   /* 0xRRGGBB, -1: Qt's */
void mq_button_set_background (MqButton *b, long color);   /* of a button, the same way */
void mq_button_set_font (MqButton *b, int pixels, int bold, int italic);   /* 0: Qt's size */
/* a combo box's entries (text and icon count) and the one shown */
void mq_button_set_items (MqButton *b, const MqListItem *items, int n, int current);
/* combo box: the user picked entry (called inside Qt's event processing) */
typedef void (*MqButtonNotify) (MqButton *b, int entry, void *data);
void mq_button_set_notify (MqButton *b, MqButtonNotify notify, void *data);
/* a slider whose handle's middle moves over length pixels: it is at pos (0 at
 * the left or the bottom), with ticks marks under it or to its right, from
 * one end to the other (0: none). Like the buttons it shows what it is told,
 * and the toolkit gets the mouse events */
void mq_button_set_slider (MqButton *b, int vertical, int length, int pos, int ticks);
/* a progress bar (no text) filled for pos of length, from the left or bottom */
void mq_button_set_progress (MqButton *b, int vertical, int length, int pos);
/* a scroll bar with the thumb at thumb_pos (from the bar's start), thumb_len
 * long; pressed: the part held (MQ_SCROLL_*, mq_style.h), or 0 */
void mq_button_set_scrollbar (MqButton *b, int vertical, int thumb_pos, int thumb_len, int pressed);
/* opens the list of a MQ_BUTTON_SELECT with these entries (MQ_ITEM_DISABLED
 * and MQ_ITEM_SEPARATOR count) on entry current (-1: none) and waits:
 * returns the entry picked, or -1 */
int mq_button_popup (MqButton *b, const MqListItem *items, int n, int current);
/* the handle's length along the slider; the widget is length + this long */
int mq_button_slider_handle (MqButton *b);
int mq_button_slider_thickness (MqButton *b);   /* and across it, without ticks */

#ifdef __cplusplus
}
#endif

#endif
