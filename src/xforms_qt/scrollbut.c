/*
 *  This file is part of the XForms library package.
 *
 *  XForms is free software; you can redistribute it and/or modify it
 *  under the terms of the GNU Lesser General Public License as
 *  published by the Free Software Foundation; either version 2.1, or
 *  (at your option) any later version.
 *
 *  XForms is distributed in the hope that it will be useful, but
 *  WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public License
 *  along with XForms.  If not, see <http://www.gnu.org/licenses/>.
 */


/**
 * \file scrollbut.c
 *
 *  This file is part of the XForms library package.
 *  Copyright (c) 1996-2002  T.C. Zhao and Mark Overmars
 *  All rights reserved.
 *
 *  Buttons for the scrollbar. Maybe of some value in general use.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <sys/types.h>
#include "include/forms.h"
#include "flinternal.h"

/* motif-on-qt: inside a Qt scroll bar the bar draws the arrows (xfq.h) */
#include "xfq.h"
#include "xfq_btn.h"


/***************************************
 ***************************************/

static void
draw_scrollbutton( FL_OBJECT * ob )
{
    FL_BUTTON_STRUCT *sp = ob->spec;
    const char *label = ob->label + ( *ob->label == '#' );
    const char *dirs = "8246",
               *d = *label ? strchr( dirs, *label ) : NULL;
    static const int kind[ ] = { MQ_BUTTON_ARROW_UP, MQ_BUTTON_ARROW_DOWN,
                                 MQ_BUTTON_ARROW_LEFT, MQ_BUTTON_ARROW_RIGHT };
    int dir = d ? d - dirs : 0,
        st = ob->active ? 0 : MQ_STYLE_DISABLED,
        aw;
    MqButton *b;

    /* in a scroll bar: the bar's end under this button, drawn by Qt
       (the slider draws the rest) */

    if ( ob->parent && ob->parent->objclass == FL_SCROLLBAR )
    {
        FL_OBJECT *p = ob->parent;
        int vert = *label == '8' || *label == '2',
            sub = *label == '8' || *label == '4',
            ext = vert ? p->w : p->h,
            len = vert ? p->h : p->w;

        if ( xfq_scrollbar( p ) )
            return;
        fl_set_clipping( ob->x, ob->y, ob->w, ob->h );
        mq_style_draw_scrollbar( flx->display, flx->win, flx->gc,
                                 p->x, p->y, p->w, p->h, vert,
                                 ext, FL_max( len - 2 * ext, 1 ),
                                 sp->val ? ( sub ? MQ_SCROLL_SUB_LINE
                                                 : MQ_SCROLL_ADD_LINE ) : 0,
                                 ob->active ? 0 : MQ_STYLE_DISABLED );
        fl_unset_clipping( );
        return;
    }

    /* one of its own: a Qt arrow button */

    if ( ( b = xfq_btn( ob, kind[ dir ] ) ) )
    {
        mq_button_set_color( b, xfq_rgb( ob->col2 ) );
        mq_button_set_background( b, xfq_rgb( ob->col1 ) );
        xfq_btn_show( ob, b, sp->val ? MQ_BUTTON_DOWN : 0, ob->x, ob->y, ob->w, ob->h );
        return;
    }
    xfq_draw( MQ_STYLE_BUTTON, st | ( sp->val ? MQ_STYLE_SUNKEN : 0 ),
              ob->x, ob->y, ob->w, ob->h, xfq_rgb( ob->col1 ) );
    aw = FL_min( ob->w, ob->h ) / 2;
    xfq_draw( MQ_STYLE_ARROW_UP + dir, st, ob->x + ( ob->w - aw ) / 2,
              ob->y + ( ob->h - aw ) / 2, aw, aw, -1 );
}


/***************************************
 * creates an object
 ***************************************/

FL_OBJECT *
fl_create_scrollbutton( int          type,
                        FL_Coord     x,
                        FL_Coord     y,
                        FL_Coord     w,
                        FL_Coord     h,
                        const char * label )
{
    FL_OBJECT *ob;

    fl_add_button_class( FL_SCROLLBUTTON, draw_scrollbutton, 0 );
    ob = fl_create_generic_button( FL_SCROLLBUTTON, type, x, y, w, h, label );
    ob->boxtype = FL_UP_BOX;
    ob->col1    = FL_COL1;
    ob->col2    = FL_COL1;
    ob->lcol    = FL_COL1;

    return ob;
}


/***************************************
 * Adds an object
 ***************************************/

FL_OBJECT *
fl_add_scrollbutton( int          type,
                     FL_Coord     x,
                     FL_Coord     y,
                     FL_Coord     w,
                     FL_Coord     h,
                     const char * label )
{
    FL_OBJECT *ob = fl_create_scrollbutton( type, x, y, w, h, label );

    fl_add_object( fl_current_form, ob );
    return ob;
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
