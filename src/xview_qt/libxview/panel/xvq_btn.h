/*
 * motif-on-qt (ours): panel buttons and choices as Qt buttons, check
 * boxes, radio buttons and combo boxes (mq_widgets.h) laid over the item's
 * rects on the panel's paint window; see xvq_btn.c.
 */
#ifndef XVQ_BTN_H
#define XVQ_BTN_H
#include <X11/Xlib.h>
#include "mq_widgets.h"

/* ip's Qt button number idx, made if need be; NULL: no window yet */
MqButton *xvq_btn (Item_info *ip, int idx, int kind);
/* shows it over rect: label (or NULL) in the item's colours, flags are
 * MQ_BUTTON_*; what the item says (inactive, hidden, focus) is added */
void xvq_btn_show (Item_info *ip, int idx, MqButton *b, Rect *rect, Panel_image *label,
                   int color_index, int flags);
void xvq_btn_hide (Item_info *ip);              /* hidden or taken off */
void xvq_btn_forget (Item_info *ip, int from);  /* from and up are gone */
/* the keyboard focus is on idx (-1: none); TRUE: Qt shows it, so XView's
 * focus window is hidden */
int xvq_btn_focus (Item_info *ip, int idx);
/* TRUE: the panel has one view, which the Qt buttons cover (a split
 * panel's other views are still drawn) */
int xvq_btn_only (Item_info *ip);
void xvq_btn_picked (MqButton *b, void (*proc) ());   /* combo box: proc(ip, entry) */

/* p_list.c */
char *xvq_utf8 (unsigned char *latin1);
unsigned *xvq_read_image (Pixrect *glyph, Pixrect *mask, int *w, int *h);
/* the same, read once and kept: the pointer stays good */
unsigned *xvq_icon (Pixrect *glyph, Pixrect *mask, int *w, int *h);
#endif
