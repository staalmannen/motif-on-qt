/*#ident "@(#)ol_sb.c	1.28 92/01/15 SMI" */

/*
 * Copyright 1990 Sun Microsystems
 */

/*
 * OPEN LOOK object drawing package
 * 
 * ol_sb.c Scrollbar Module
 */

#include <stdio.h>
#include <malloc.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include "olgx_impl.h"
/* motif-on-qt: Qt's style (xvq.h) */
#include "xvq.h"


/*
 * olgx_draw_scrollbar() Renders the whole scrollbar including the elevator,
 * anchor and proportional indicator Public Routine
 */


/*
 * olgx_draw_elevator() Renders the elevator of the scrollbar
 */


void
olgx_draw_elevator(info, win, x, y, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, state;
{
    /* motif-on-qt: a short Qt scroll bar whose arrows and thumb are the
       elevator's three parts (line backward, drag, line forward) */
    int vertical = !(state & OLGX_HORIZONTAL);
    int w = ScrollbarElevator_Width(info);
    int sbh = (state & OLGX_ABBREV) ? info->abbsb_height : ScrollbarElevator_Height(info);
    int third = (state & OLGX_ABBREV) ? sbh / 2 : sbh / 3;
    int tlen = (state & OLGX_ABBREV) ? 0 : sbh - 2 * third;
    int pressed = (state & OLGX_SCROLL_FORWARD) ? MQ_SCROLL_ADD_LINE
                  : (state & OLGX_SCROLL_BACKWARD) ? MQ_SCROLL_SUB_LINE
                  : (state & OLGX_SCROLL_ABSOLUTE) ? MQ_SCROLL_THUMB : 0;
    int st = (state & OLGX_INACTIVE) ? MQ_STYLE_DISABLED : 0;

    if (vertical)
        mq_style_draw_scrollbar(info->dpy, win, xvq_gc(info), x, y, w, sbh, 1,
                                third, tlen, pressed, st);
    else
        mq_style_draw_scrollbar(info->dpy, win, xvq_gc(info), x, y, sbh, w, 0,
                                third, tlen, pressed, st);
}



/*
 * olgx_scroll_stipple_rects () Private Routine olgx_scroll_stipple_rect
 * filles rectangles(struct Xrectangles) with the grey stipple. The
 * diffreence beteween olgx_stipple_rect and olgx_scroll_stipple_rects is  it
 * uses a different background and foreground color for the same stipple and
 * hence a new GC called SCROLL_GREY_GC
 * 
 */


void
olgx_scroll_stipple_rects(info, win, rects, numrects)
    Graphics_info  *info;
    Window          win;
    XRectangle     *rects;
    int             numrects;
{


    /* Check to see if the GC already exists */
    /* else Create a new one                 */

    if (!info->gc_rec[OLGX_SCROLL_GREY_GC])
	olgx_initialise_gcrec(info, OLGX_SCROLL_GREY_GC);

    XFillRectangles(info->dpy, win, info->gc_rec[OLGX_SCROLL_GREY_GC]->gc,
		    rects, numrects);

}







/* motif-on-qt: a scroll bar of Qt's style, in XView's arrangement: the
 * groove along the cable, and the elevator as a short Qt scroll bar whose
 * arrows and thumb are the elevator's three parts (line backward, drag,
 * line forward), so the bar works as XView's does */
void
olgx_draw_scrollbar(ginfo, win, x, y, length, elev_pos, old_elev_pos,
		    prop_pos, prop_length, state)
    Graphics_info  *ginfo;
    Window          win;
    int             x, y, length, elev_pos, old_elev_pos, prop_pos, prop_length, state;
{
    int vertical = !(state & OLGX_HORIZONTAL);
    int w = ScrollbarElevator_Width(ginfo);
    int sbh = (state & OLGX_ABBREV) ? ginfo->abbsb_height : ScrollbarElevator_Height(ginfo);
    int eb = Vertsb_Endbox_Height(ginfo);
    int st = (state & OLGX_INACTIVE) ? MQ_STYLE_DISABLED : 0;
    GC gc;

    gc = xvq_gc(ginfo);
    if (!(state & OLGX_ABBREV)) {
        /* the groove between the anchors: a Qt bar whose arrows fall
           outside the clip */
        int g0 = (vertical ? y : x) + eb + 1, glen = length - 2 * (eb + 1);
        XRectangle r;

        if (glen > 0) {
            r.x = vertical ? x : g0;
            r.y = vertical ? g0 : y;
            r.width = vertical ? w : glen;
            r.height = vertical ? glen : w;
            XSetClipRectangles(ginfo->dpy, gc, 0, 0, &r, 1, Unsorted);
            if (vertical)
                mq_style_draw_scrollbar(ginfo->dpy, win, gc, x, g0 - w, w, glen + 2 * w, 1,
                                        elev_pos - g0 + w, sbh, 0, st);
            else
                mq_style_draw_scrollbar(ginfo->dpy, win, gc, g0 - w, y, glen + 2 * w, w, 0,
                                        elev_pos - g0 + w, sbh, 0, st);
            XSetClipMask(ginfo->dpy, gc, None);
        }
    }
    /* the elevator */
    if (vertical)
        olgx_draw_elevator(ginfo, win, x, elev_pos, state);
    else
        olgx_draw_elevator(ginfo, win, elev_pos, y, state);
}
