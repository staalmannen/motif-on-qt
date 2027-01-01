/*
 * motif-on-qt (ours): panel buttons and choices as Qt buttons, check
 * boxes, radio buttons and combo boxes (mq_widgets.h) laid over the item's
 * rects, a set in each view of a split panel; see xvq_btn.c.
 */
#ifndef XVQ_BTN_H
#define XVQ_BTN_H
#include <X11/Xlib.h>
#include "mq_widgets.h"

/* ip's Qt button number idx in the view pw, made if need be; NULL: no
 * window yet */
MqButton *xvq_btn (Item_info *ip, int idx, int kind, Xv_Window pw);
/* shows it over rect: label (or NULL) in the item's colours, flags are
 * MQ_BUTTON_*; what the item says (inactive, hidden, focus) is added */
void xvq_btn_show (Item_info *ip, MqButton *b, Rect *rect, Panel_image *label,
                   int color_index, int flags);
void xvq_btn_hide (Item_info *ip);              /* hidden or taken off */
void xvq_btn_forget (Item_info *ip, int from);  /* from and up are gone */
/* the keyboard focus is on idx (-1: none); TRUE: Qt shows it, so XView's
 * focus window is hidden */
int xvq_btn_focus (Item_info *ip, int idx);
void xvq_btn_picked (MqButton *b, void (*proc) ());   /* combo box: proc(ip, entry) */

/* TRUE: win is the paint window of one of panel's views (not of one taken
 * away, whose windows linger) */
int xvq_in_view (Panel_info *panel, Window win);
/* the X window of the view with the keyboard focus, or None */
Window xvq_focus_window (Panel_info *panel);

/* p_list.c */
char *xvq_utf8 (unsigned char *latin1);
unsigned *xvq_read_image (Pixrect *glyph, Pixrect *mask, int *w, int *h);
/* the same, read once and kept: the pointer stays good */
unsigned *xvq_icon (Pixrect *glyph, Pixrect *mask, int *w, int *h);
#endif
