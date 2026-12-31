/* Qt's style drawing for toolkits that run on motif-on-qt's Xlib (FOX,
 * FLTK ...), which draw their own widgets with Xlib: a toolkit's box,
 * frame and indicator drawing can hand the job to Qt's style (the
 * desktop's look) and take its colours from Qt's palette. A plain C
 * interface, so a toolkit's replacement source needs no Qt headers. */
#ifndef MQ_STYLE_H
#define MQ_STYLE_H

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what to draw */
enum {
  MQ_STYLE_BUTTON = 1,     /* a push button's bevel (background and frame) */
  MQ_STYLE_TOOL_BUTTON,    /* a flat tool button's panel (nothing unless raised, sunken or on) */
  MQ_STYLE_FIELD,          /* a text field: base colour inside a sunken edit frame */
  MQ_STYLE_FRAME,          /* a frame around a panel: raised, or sunken with MQ_STYLE_SUNKEN */
  MQ_STYLE_PANEL,          /* a panel of the window colour, no frame */
  MQ_STYLE_CHECK,          /* a check box indicator */
  MQ_STYLE_RADIO,          /* a radio button indicator */
  MQ_STYLE_GROUP_FRAME,    /* a group box's frame */
  MQ_STYLE_MENU_BAR,       /* a menu bar's background */
  MQ_STYLE_PROGRESS_GROOVE, /* a progress bar / slider trough */
  MQ_STYLE_ARROW_UP,       /* an arrow (as on spin and scroll buttons), no button */
  MQ_STYLE_ARROW_DOWN,
  MQ_STYLE_ARROW_LEFT,
  MQ_STYLE_ARROW_RIGHT,
  MQ_STYLE_COMBO,          /* a (not editable) combo box: button face with its drop-down arrow */
  MQ_STYLE_TAB_TOP,        /* a tab's shape (MQ_STYLE_ON: the current tab), for tabs along an edge */
  MQ_STYLE_TAB_BOTTOM,
  MQ_STYLE_TAB_LEFT,
  MQ_STYLE_TAB_RIGHT,
  MQ_STYLE_TAB_PANE,       /* the frame of a tab widget's pages */
  MQ_STYLE_HEADER,         /* a column or row header section (MQ_STYLE_SUNKEN pressed) */
  MQ_STYLE_MENU_BAR_ITEM,  /* a menu bar title's background, no text (MQ_STYLE_ON: its
                              menu is open; MQ_STYLE_HOVER: under the pointer) */
  MQ_STYLE_FOCUS_RECT,     /* the keyboard focus frame around a widget's contents */
  MQ_STYLE_TOOLBAR_HANDLE, /* a tool bar's grip (vertical grip when taller than wide) */
  MQ_STYLE_SIZE_GRIP,      /* a window's resize corner (bottom right) */
  MQ_STYLE_SEPARATOR,      /* a separator line (vertical when taller than wide) */
  MQ_STYLE_BRANCH,         /* a tree item's expander (MQ_STYLE_ON: expanded) */
  MQ_STYLE_WINDOW_FRAME,   /* the frame around a sub-window (MDI child) */
  MQ_STYLE_DOCK_TITLE,     /* a dock window's title bar, no text */
  MQ_STYLE_MDI_MINIMIZE,   /* a maximized sub-window's buttons, as in a menu bar */
  MQ_STYLE_MDI_RESTORE,
  MQ_STYLE_MDI_CLOSE,
  MQ_STYLE_MENU,           /* a popup menu's background and frame */
  MQ_STYLE_MENU_ITEM,      /* a menu item's background, no text (MQ_STYLE_ON: highlighted) */
  MQ_STYLE_SIZE_GRIP_TOP_LEFT,    /* resize corners at the other corners */
  MQ_STYLE_SIZE_GRIP_TOP_RIGHT,
  MQ_STYLE_SIZE_GRIP_BOTTOM_LEFT
};

/* Parts of a sub-window's title bar for mq_style_draw_title_bar */
enum {
  MQ_TITLE_BAR = 0,        /* the bar's background only, no text or buttons */
  MQ_TITLE_MENU, MQ_TITLE_MINIMIZE, MQ_TITLE_MAXIMIZE, MQ_TITLE_RESTORE, MQ_TITLE_CLOSE
};

/* A sub-window's title bar at (x, y, width, height), which may reach past
 * the drawable (a button window draws its slice of its parent's bar).
 * MQ_STYLE_ON: the window is active. part MQ_TITLE_BAR draws the
 * background; the button parts draw the background and Qt's button,
 * centred on (px, py, pw, ph) and clipped to it (MQ_STYLE_SUNKEN pressed,
 * MQ_STYLE_HOVER under the pointer). */
void mq_style_draw_title_bar (Display *dpy, Drawable d, GC gc, int x, int y, int width, int height,
                              int state, int part, int px, int py, int pw, int ph);

/* state */
enum {
  MQ_STYLE_SUNKEN = 1,     /* pressed / sunken */
  MQ_STYLE_DISABLED = 2,
  MQ_STYLE_FOCUS = 4,
  MQ_STYLE_HOVER = 8,
  MQ_STYLE_ON = 16,        /* checked */
  MQ_STYLE_DEFAULT = 32,   /* the default button */
  MQ_STYLE_RAISED = 64,    /* raised (tool buttons, frames) */
  MQ_STYLE_PARTIAL = 128   /* a check box neither on nor off */
};

/* Draws kind in the rectangle of drawable d, clipped as gc clips.
 * rgb >= 0 (0xRRGGBB) is the toolkit's colour for the element's
 * background (a button's, a field's base); -1 for the style's own. */
void mq_style_draw (Display *dpy, Drawable d, GC gc, int kind, int state,
                    int x, int y, int width, int height, long rgb);

/* A scroll bar in the rectangle, drawn by Qt's style with its thumb where
 * the toolkit has it: thumb_pos and thumb_len in pixels along the bar
 * from its start (x or y), arrows included. pressed: which part the
 * pointer holds (MQ_SCROLL_*), or 0. state: MQ_STYLE_DISABLED / HOVER. */
enum { MQ_SCROLL_SUB_LINE = 1, MQ_SCROLL_ADD_LINE, MQ_SCROLL_THUMB, MQ_SCROLL_SUB_PAGE, MQ_SCROLL_ADD_PAGE };
void mq_style_draw_scrollbar (Display *dpy, Drawable d, GC gc, int x, int y, int width, int height,
                              int vertical, int thumb_pos, int thumb_len, int pressed, int state);

/* A slider (groove and handle) in the rectangle, drawn by Qt's style
 * with the handle's centre at handle_center pixels from the start (x or
 * y) where the toolkit has it. ticks: 0 none, 1 above/left, 2 below/right,
 * 3 both. pressed: the handle is held. */
void mq_style_draw_slider (Display *dpy, Drawable d, GC gc, int x, int y, int width, int height,
                           int vertical, int handle_center, int ticks, int pressed, int state);

/* A dial (knob) whose pointer is at angle_deg degrees, measured clockwise
 * from straight down, as FLTK measures it. Qt's dial covers 30..330.
 * MQ_STYLE_ON: with notches (tick marks). */
void mq_style_draw_dial (Display *dpy, Drawable d, GC gc, int x, int y, int width, int height,
                         double angle_deg, int state);

/* The rectangle a combo box face (MQ_STYLE_COMBO) leaves for its text */
void mq_style_combo_text_rect (int x, int y, int width, int height, int *rx, int *ry, int *rw, int *rh);

/* A progress bar: done is the fraction done in 1/10000; text (UTF-8, or
 * NULL) is drawn on it, as Qt does */
void mq_style_draw_progress (Display *dpy, Drawable d, GC gc, int x, int y, int width, int height,
                             int vertical, int done, const char *text, int state);

/* Qt's scroll bar width */
int mq_style_scrollbar_extent (void);

/* Qt's palette, as 0xRRGGBB */
enum {
  MQ_PALETTE_WINDOW, MQ_PALETTE_WINDOW_TEXT, MQ_PALETTE_BASE, MQ_PALETTE_TEXT,
  MQ_PALETTE_BUTTON, MQ_PALETTE_BUTTON_TEXT, MQ_PALETTE_HIGHLIGHT,
  MQ_PALETTE_HIGHLIGHTED_TEXT, MQ_PALETTE_MID, MQ_PALETTE_DARK, MQ_PALETTE_LIGHT,
  MQ_PALETTE_TOOLTIP_BASE, MQ_PALETTE_TOOLTIP_TEXT, MQ_PALETTE_DISABLED_TEXT,
  MQ_PALETTE_COUNT
};
unsigned int mq_style_palette (int role);

/* Qt's application font: family and size in points (as the toolkits
 * size fonts); family is written to buf (UTF-8) */
int mq_style_font (char *family, int size);

#ifdef __cplusplus
}
#endif

#endif
