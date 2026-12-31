/*#ident "@(#)ol_draw.c	1.34 93/06/28 SMI" */

/*
 * Copyright 1990 Sun Microsystems
 */

/*
 * OPEN LOOK object drawing package Sun Microsystems, Inc.
 */

#include <stdio.h>
#include <X11/Xlib.h>

#include "olgx_impl.h"
/* motif-on-qt: Qt's style (xvq.h) */
#include "xvq.h"

/* Returns a font-dependent base offset for labels instead of using
   info->base_off directly.  Important for OLIT where label font
   may differ significantly from the glyph font. */
int
olgx_calc_font_offset(info, height, state)
     Graphics_info *info;
     int height;
     int state;
{
    int offset = info->base_off;
    int direction, ascent, descent;
    XCharStruct overall;

    if ((state & OLGX_LABEL_IS_PIXMAP) || (state & OLGX_LABEL_IS_XIMAGE)) {
	return offset;
    }
#ifdef OW_I18N
    if (Olgx_Flags(info) & OLGX_FONTSET) {
	XFontSetExtents *fx;
	fx = XExtentsOfFontSet(info->textfontset);
	if ((int)(offset - fx->max_logical_extent.y) >= (int)height) {
	    offset = height -
		(int)(height - fx->max_logical_extent.height) / 2 +
		fx->max_logical_extent.y;
	    if (offset <= 1) {
		offset = 2;
	    }
	}
    } else {
	XTextExtents(TextFont_Struct(info), NULL, 0,
		     &direction, &ascent, &descent,
		     &overall);
	if ((ascent + offset - 2) >= height) {
	    offset = descent -
		(int)(ascent + descent - height) / 2;
	    if (offset <= 1) {
		offset = 2;
	    }
	}
    }
#else
    XTextExtents(TextFont_Struct(info), NULL, 0,
		 &direction, &ascent, &descent,
		 &overall);
    if ((ascent + offset - 2) >= height) {
	offset = descent -
	    (int)(ascent + descent - height) / 2;
	if (offset <= 1) {
	    offset = 2;
	}
    }
#endif /* OW_I18N */
    return offset;
}


void
olgx_draw_box(info, win, x, y, width, height, state, fill_in)
    Graphics_info  *info;
    Window          win;
    int             x, y, width, height, state;
    Bool            fill_in;
{
    /* motif-on-qt: Qt's frame, raised or (invoked) sunken, on the window
       colour when filled; a box round a whole popup window (XView's menus)
       is Qt's menu frame */
    XWindowAttributes wa;

    if (width <= 0 || height <= 0)
        return;
    if (x == 0 && y == 0 && !(state & OLGX_INVOKED)
        && XGetWindowAttributes(info->dpy, win, &wa) && wa.override_redirect
        && wa.width == width && wa.height == height) {
        xvq_draw(info, win, MQ_STYLE_MENU, 0, x, y, width, height);
        return;
    }
    if (fill_in)
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, width, height);
    xvq_draw(info, win, MQ_STYLE_FRAME, (state & OLGX_INVOKED) ? MQ_STYLE_SUNKEN : MQ_STYLE_RAISED,
             x, y, width, height);
}


void
olgx_draw_drop_target(info, win, label, x, y, state)
    Graphics_info  *info;
    Window          win;
    void           *label;
    int             x, y, state;
{
    /* motif-on-qt: a Qt field; lines in it while it holds something
       (invoked), greyed while busy */
    int w = info->dtarget_width, h = info->dtarget_height;
    int st = (state & (OLGX_BUSY | OLGX_INACTIVE)) ? MQ_STYLE_DISABLED : 0;
    int ly;

    xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, w, h);
    xvq_draw(info, win, MQ_STYLE_FIELD, st, x, y, w, h);
    if (state & OLGX_INVOKED) {
        unsigned long old = xvq_text_colour(info, MQ_PALETTE_MID);

        for (ly = y + 5; ly < y + h - 4; ly += 3)
            XDrawLine(info->dpy, win, info->gc_rec[OLGX_TEXTGC]->gc, x + 4, ly, x + w - 5, ly);
        xvq_text_colour_restore(info, old);
    }
}
     
     

     



/* motif-on-qt: a choice as one of a row of Qt toggle buttons */
void
olgx_draw_choice_item(info, win, x, y, width, height, label, state)
    Graphics_info  *info;
    Window          win;
    void           *label;
    int             x, y, width, height, state;
{
    int st;

    st = (state & OLGX_INACTIVE ? MQ_STYLE_DISABLED : 0)
         | (state & OLGX_INVOKED ? MQ_STYLE_ON | MQ_STYLE_SUNKEN : 0);
    if (state & OLGX_MENU_ITEM) {	/* a menu's item: Qt's menu item */
        xvq_draw(info, win, MQ_STYLE_MENU_ITEM, st & (MQ_STYLE_ON | MQ_STYLE_DISABLED),
                 x, y, width + 1, height + 1);
        if (label && !(state & OLGX_LABEL_IS_PIXMAP)) {
            int off = info->button_height > 20 ? info->base_off + 2 : info->base_off;
            unsigned long old = 0;

            if (st)
                old = xvq_text_colour(info, (st & MQ_STYLE_DISABLED) ? MQ_PALETTE_DISABLED_TEXT
                                                                     : MQ_PALETTE_HIGHLIGHTED_TEXT);
            olgx_draw_text(info, win, label, x + off,
                           y + height - olgx_calc_font_offset(info, height, state & ~OLGX_INVOKED),
                           width - off, state & ~(OLGX_INVOKED | OLGX_INACTIVE));
            if (st)
                xvq_text_colour_restore(info, old);
            return;
        }
    } else {
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, width + 1, height + 1);
        xvq_draw(info, win, MQ_STYLE_BUTTON, st, x, y, width + 1, height + 1);
    }
    if (!label)
        return;
    if (state & OLGX_LABEL_IS_PIXMAP) {
        int cx = (width - ((Pixlabel *) label)->width) >> 1;
        int cy = (height - ((Pixlabel *) label)->height) >> 1;

        olgx_draw_pixmap_label(info, win, ((Pixlabel *) label)->pixmap,
                               x + (cx > 0 ? cx : 0), y + (cy > 0 ? cy : 0),
                               ((Pixlabel *) label)->width, ((Pixlabel *) label)->height,
                               state & ~OLGX_INVOKED);
    } else {
        int off = info->button_height > 20 ? info->base_off + 2 : info->base_off;

        xvq_draw_text(info, win, label, x + off,
                       y + height - olgx_calc_font_offset(info, height, state & ~OLGX_INVOKED),
                       width - off, state & ~OLGX_INVOKED);
    }
}
