/*#ident "@(#)ol_misc.c	1.26 93/06/28 SMI" */

/*
 * Copyright 1990 Sun Microsystems
 */

/*
 * OPEN LOOK object drawing package Sun Microsystems, Inc.
 * 
 * ol_misc.c Window adornment module
 */

#include <stdio.h>
#include <X11/Xlib.h>

#include "olgx_impl.h"
/* motif-on-qt: Qt's style (xvq.h) */
#include "xvq.h"

void
olgx_draw_resize_corner(info, win, x, y, type, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, type;
    int             state;
{
    /* motif-on-qt: Qt's size grip, for the corner it stands in */
    static const int kind[4] = { MQ_STYLE_SIZE_GRIP_TOP_LEFT, MQ_STYLE_SIZE_GRIP_TOP_RIGHT,
                                 MQ_STYLE_SIZE_GRIP, MQ_STYLE_SIZE_GRIP_BOTTOM_LEFT };
    int s = ResizeArm_Width(info);

    xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, s, s);
    xvq_draw(info, win, kind[type & 3], state & OLGX_INVOKED ? MQ_STYLE_SUNKEN : 0, x, y, s, s);
}

void
olgx_draw_pushpin(info, win, x, y, type)
    Graphics_info  *info;
    Window          win;
    int             x, y, type;
{
    /* motif-on-qt: a Qt tool button, pressed in while the pin is in,
       holding a pin drawn in Qt's text colour: seen from the side while
       out, its head from the front while in. The default is framed. */
    int w = info->pp_width, h = info->pp_height;
    int in = (type & OLGX_PUSHPIN_IN) != 0, off = (type & OLGX_INACTIVE) != 0;
    int my = y + h / 2, r = h / 4 > 2 ? h / 4 : 2;
    unsigned long old;
    GC gc;

    if (type & OLGX_ERASE)
        XClearArea(info->dpy, win, x, y, 29, 17, 0);
    xvq_draw(info, win, MQ_STYLE_TOOL_BUTTON,
             (in ? MQ_STYLE_SUNKEN | MQ_STYLE_ON : MQ_STYLE_RAISED) | (off ? MQ_STYLE_DISABLED : 0),
             x, y, w, h);
    old = xvq_text_colour(info, off ? MQ_PALETTE_DISABLED_TEXT : MQ_PALETTE_WINDOW_TEXT);
    gc = info->gc_rec[OLGX_TEXTGC]->gc;
    if (in)
        XFillArc(info->dpy, win, gc, x + w / 2 - r, my - r, 2 * r, 2 * r, 0, 360 * 64);
    else {
        XDrawLine(info->dpy, win, gc, x + 3, my, x + w - 4 - r, my);
        XFillRectangle(info->dpy, win, gc, x + w - 4 - r, my - r, r, 2 * r + 1);
        XDrawLine(info->dpy, win, gc, x + w - 4, my - r - 1, x + w - 4, my + r + 1);
    }
    xvq_text_colour_restore(info, old);
    if ((type & OLGX_DEFAULT) && !in)
        xvq_draw(info, win, MQ_STYLE_FOCUS_RECT, 0, x, y, w, h);
}

/*
 * olgx_draw_check_box()
 * 
 * Render a 3D check box.
 */


/*
 * Keep this function here. It's only one line, but later on it will handle
 * the distinction between 2D and 3D text ledges. They are different, and the
 * application shouldn't handle this.
 */

void
olgx_draw_text_ledge(info, win, x, y, width)
    Graphics_info  *info;
    Window          win;
    int             x, y, width;
{
    /* motif-on-qt: a line in Qt's dark colour (Qt's separator is too faint
       for a text field's underline) */
    unsigned long old = xvq_text_colour(info, MQ_PALETTE_DARK);

    XDrawLine(info->dpy, win, info->gc_rec[OLGX_TEXTGC]->gc, x, y, x + width - 1, y);
    xvq_text_colour_restore(info, old);
}


/* motif-on-qt: Qt's check box */
void
olgx_draw_check_box(info, win, x, y, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, state;
{
    int w, h;

    w = CheckBox_Width(info);
    h = CheckBox_Height(info);
    xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, w, h);
    xvq_draw(info, win, MQ_STYLE_CHECK, xvq_state(state) | (state & OLGX_CHECKED ? MQ_STYLE_ON : 0),
             x, y, w, h);
}
