/*#ident "@(#)ol_slider.c	1.23 93/06/28 SMI" */

/*
 * Copyright 1990 Sun Microsystems
 */

/*
 * OPEN LOOK object drawing package
 * 
 * ol_slider.c Slider Module
 */

#include <stdio.h>
#include <X11/Xlib.h>

#include "olgx_impl.h"
/* motif-on-qt: Qt's style (xvq.h) */
#include "xvq.h"

/*
 * motif-on-qt: the older entry points, kept for programs that call them,
 * draw through olgx_draw_slider and olgx_draw_gauge below (Qt's slider and
 * progress bar); their values are turned back into those the two take, as
 * the genuine olgx_draw_slider/_gauge turned them the other way
 */

void
olgx_draw_horizontal_slider(info, win, x, y, width, value, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, width, value, state;
{
    olgx_draw_slider(info, win, x, y, width, value, value, state & ~(OLGX_VERTICAL | OLGX_UPDATE));
}


void
olgx_draw_vertical_slider(info, win, x, y, height, value, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, height, value, state;
{
    int v = height - value - HorizSliderControl_Width(info);

    olgx_draw_slider(info, win, x, y, height, v, v, (state & ~OLGX_UPDATE) | OLGX_VERTICAL);
}


void
olgx_draw_horiz_gauge(info, win, x, y, width, value)
    Graphics_info  *info;
    Window          win;
    int             x, y, width, value;
{
    olgx_draw_gauge(info, win, x, y, width, value, value, 0);
}


void
olgx_draw_vertical_gauge(info, win, x, y, width, value)
    Graphics_info  *info;
    Window          win;
    int             x, y, width, value;
{
    olgx_draw_gauge(info, win, x, y, width, width - value, width - value, OLGX_VERTICAL);
}


/* motif-on-qt: Qt's slider, its handle where XView has its control */
void
olgx_draw_slider(info, win, x, y, width, oldval, newval, state)
    Graphics_info  *info;
    Window          win;
    int             x, y, width, oldval, newval, state;
{
    int cw = HorizSliderControl_Width(info), ch = HorizSliderControl_Height(info);
    int st;

    st = state & OLGX_INACTIVE ? MQ_STYLE_DISABLED : 0;
    if (state & OLGX_VERTICAL) {
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, ch, width);
        mq_style_draw_slider(info->dpy, win, xvq_gc(info), x, y, ch, width, 1,
                             width - newval - cw + cw / 2, 0, 0, st);
    } else {
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, width, ch);
        mq_style_draw_slider(info->dpy, win, xvq_gc(info), x, y, width, ch, 0,
                             newval + cw / 2, 0, 0, st);
    }
}


/* motif-on-qt: Qt's progress bar */
void
olgx_draw_gauge(info, win, x, y, width, oldval, newval, state)
    Graphics_info  *info;
    Window          win;
    int             x, y;
    int             width;
    int             newval, oldval;
    int             state;
{
    int gh = Gauge_EndCapHeight(info), done;

    done = width > 0 ? (int) (10000.0 * newval / width) : 0;
    done = done < 0 ? 0 : done > 10000 ? 10000 : done;
    if (state & OLGX_VERTICAL) {
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, gh, width);
        mq_style_draw_progress(info->dpy, win, xvq_gc(info), x, y, gh, width, 1, done, NULL,
                               state & OLGX_INACTIVE ? MQ_STYLE_DISABLED : 0);
    } else {
        xvq_draw(info, win, MQ_STYLE_PANEL, 0, x, y, width, gh);
        mq_style_draw_progress(info->dpy, win, xvq_gc(info), x, y, width, gh, 0, done, NULL,
                               state & OLGX_INACTIVE ? MQ_STYLE_DISABLED : 0);
    }
}
