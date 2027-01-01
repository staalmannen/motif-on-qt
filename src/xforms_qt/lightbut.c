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
 * \file lightbut.c
 *
 *  This file is part of the XForms library package.
 *  Copyright (c) 1996-2002  T.C. Zhao and Mark Overmars
 *  All rights reserved.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <sys/types.h>
#include "include/forms.h"
#include "flinternal.h"

/* motif-on-qt: Qt's check box (a radio one's: radio button) for the light */
#include "xfq.h"
#include "xfq_btn.h"


/***************************************
 * Draws the lightbutton
 ***************************************/

static void
draw_lightbutton( FL_OBJECT * ob )
{
    FL_Coord xx,
             yy,
             ww,
             absbw = FL_abs( ob->bw );
    FL_BUTTON_STRUCT *sp = ob->spec;
    int radio = ob->type == FL_RADIO_BUTTON;

    fl_draw_box( ob->boxtype == FL_UP_BOX ? FL_FLAT_BOX : ob->boxtype,
                 ob->x, ob->y, ob->w, ob->h, FL_LIGHTBUTTON_TOPCOL, ob->bw );

    if (    ob->type != FL_RETURN_BUTTON
         && xfq_mark( ob, radio ? MQ_BUTTON_RADIO : MQ_BUTTON_CHECK ) )
        return;

    ww = FL_max( FL_min( 0.6 * ob->h, 16 ), FL_LIGHTBUTTON_MINSIZE );
    xx = ob->x + 1.5 * FL_max( absbw, 3 ) + 1;
    yy = ob->y + ( ob->h - ww ) / 2;
    xfq_draw( radio ? MQ_STYLE_RADIO : MQ_STYLE_CHECK,
              ( sp->val ? MQ_STYLE_ON : 0 )
              | ( ob->active ? 0 : MQ_STYLE_DISABLED ), xx, yy, ww, ww, -1 );

    /* Draw the label */

    if ( fl_is_center_lalign( ob->align ) )
        fl_draw_text( FL_ALIGN_LEFT, xx + ww + 1, ob->y, ob->w - ww - 3,
                      ob->h, ob->lcol, ob->lstyle, ob->lsize, ob->label );
    else
        fl_draw_object_label( ob );

    ww = 0.75f * ob->h;
    if ( ww < absbw + 1 )
        ww = absbw + 1;

    if ( ob->type == FL_RETURN_BUTTON )
        fl_draw_text( 0, ob->x + ob->w - ww, ob->y + 0.2 * ob->h,
                      0.6 * ob->h, 0.6 * ob->h,
                      ob->lcol, 0, 0, "@returnarrow" );
}


/***************************************
 * Creates a light-button object
 ***************************************/

FL_OBJECT *
fl_create_lightbutton( int          type,
                       FL_Coord     x,
                       FL_Coord     y,
                       FL_Coord     w,
                       FL_Coord     h,
                       const char * label )
{
    FL_OBJECT *ob;

    fl_add_button_class( FL_LIGHTBUTTON, draw_lightbutton, NULL );
    ob = fl_create_generic_button( FL_LIGHTBUTTON, type, x, y, w, h, label );

    ob->boxtype = FL_LIGHTBUTTON_BOXTYPE;
    ob->col1    = FL_LIGHTBUTTON_COL1;
    ob->col2    = FL_LIGHTBUTTON_COL2;
    ob->align   = FL_LIGHTBUTTON_ALIGN;
    ob->lcol    = FL_LIGHTBUTTON_LCOL;

    return ob;
}


/***************************************
 * Adds an object
 ***************************************/

FL_OBJECT *
fl_add_lightbutton( int          type,
                    FL_Coord     x,
                    FL_Coord     y,
                    FL_Coord     w,
                    FL_Coord     h,
                    const char * label )
{
    FL_OBJECT *ob = fl_create_lightbutton( type, x, y, w, h, label );

    fl_add_object( fl_current_form, ob );
    return ob;
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
