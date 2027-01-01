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
 * \file sldraw.c
 *
 *  This file is part of the XForms library package.
 *  Copyright (c) 1996-2002  T.C. Zhao and Mark Overmars
 *  All rights reserved.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "include/forms.h"
#include "flinternal.h"
#include "private/pslider.h"

/* motif-on-qt: Qt's sliders, scroll bars and progress bars (xfq.h) */
#include "xfq.h"
#include "xfq_btn.h"


#define IS_FLATORDOWN( t )  ( IS_FLATBOX( t ) || t == FL_DOWN_BOX )

#define IS_FLATORUPBOX( t ) ( IS_FLATBOX( t ) || t == FL_UP_BOX )


/***************************************
 ***************************************/

static double
flinear( double val,
         double smin,
         double smax,
         double gmin,
         double gmax )
{
    return smin == smax ?
           gmax : ( gmin + ( gmax - gmin ) * ( val - smin ) / ( smax - smin ) );
}


/***************************************
 ***************************************/

void
fli_calc_slider_size( FL_OBJECT          * ob,
                      FLI_SCROLLBAR_KNOB * knob )
{
    FLI_SLIDER_SPEC *sp = ob->spec;
    double val  = sp->min == sp->max ?
                  0.5 : ( sp->val - sp->min ) / ( sp->max - sp->min );
    double size = sp->slsize;
    FL_COORD bw = ob->bw;
    int absbw = FL_abs( bw );
    int fudge1 = IS_FLATORUPBOX( ob->boxtype ) ? 0 : ( bw == -2 || bw >= 2 );
    int fudge2 = IS_FLATORUPBOX( ob->boxtype ) ?
                 0 : ( 2 * ( bw == -2 ) + ( bw >= 2 ) );

    if ( ob->type == FL_VERT_FILL_SLIDER || ob->type == FL_VERT_PROGRESS_BAR )
    {
        int inv = sp->min > sp->max;

        knob->h = ( inv ? 1 - val : val ) * ( sp->h - 2 * absbw );
        knob->y = inv ? sp->h - absbw - knob->h : absbw;
        knob->w = sp->w - 2 * absbw;
        knob->x = absbw;
        return;
    }
    else if (    ob->type == FL_HOR_FILL_SLIDER
              || ob->type == FL_HOR_PROGRESS_BAR )
    {
        knob->w = val * ( sp->w - 2 * absbw );
        knob->x = absbw;
        knob->h = sp->h - 2 * absbw;
        knob->y = absbw;
        return;
    }

    if ( IS_VSLIDER( ob ) )
    {
        knob->h = size * ( sp->h - 2 * absbw );
    
        if ( IS_SCROLLBAR( ob ) && knob->h < MINKNOB_SB )
            knob->h = MINKNOB_SB;
        else if (    ! IS_SCROLLBAR( ob )
                  && knob->h < 2 * absbw + MINKNOB_SL )
            knob->h = 2 * absbw + MINKNOB_SL;

        if ( ob->type == FL_VERT_BROWSER_SLIDER2 )
        {
            knob->h = size * sp->h;
            knob->y = flinear( val, 0.0, 1.0, 0, sp->h - knob->h );
            knob->x = 1 + IS_FLATORDOWN( ob->boxtype );
            knob->w = sp->w - 2 - 2 * IS_FLATORDOWN( ob->boxtype );
        }
        else if (    ob->type == FL_VERT_THIN_SLIDER
                  || ob->type == FL_VERT_BASIC_SLIDER )
        {
            knob->h = size * sp->h;
            knob->y = flinear( val, 0.0, 1.0, 0, sp->h - knob->h );
            knob->w = sp->w + fudge2;
            knob->x = - fudge1;
        }
        else
        {
            knob->y = flinear( val, 0.0, 1.0, absbw, sp->h - absbw - knob->h );
            knob->w = sp->w - 2 * absbw;
            knob->x = absbw;
        }

        return;
    }
    else
    {
        knob->w = size * ( sp->w - 2 * absbw );

        if ( IS_SCROLLBAR( ob ) && knob->w < MINKNOB_SB )
            knob->w = MINKNOB_SB;
        else if (    ! IS_SCROLLBAR( ob )
                  && knob->w < 2 * absbw + MINKNOB_SL )
            knob->w = 2 * absbw + MINKNOB_SL;

        if ( ob->type == FL_HOR_BROWSER_SLIDER2 )
        {
            knob->w = size * sp->w;
            knob->x = flinear( val, 0.0, 1.0, 0, sp->w - knob->w );
            knob->h = sp->h - 2 * ( 1 + IS_FLATORDOWN( ob->boxtype ) );
            knob->y = 1 + IS_FLATORDOWN( ob->boxtype );
        }
        else if (    ob->type == FL_HOR_THIN_SLIDER
                  || ob->type == FL_HOR_BASIC_SLIDER )
        {
            knob->w = size * sp->w;
            knob->x = flinear( val, 0.0, 1.0, 0, sp->w - knob->w );
            knob->h = sp->h + fudge2;
            knob->y = - fudge1;
        }
        else
        {
            knob->x = flinear( val, 0.0, 1.0, absbw, sp->w - absbw - knob->w );
            knob->h = sp->h - 2 * absbw;
            knob->y = absbw;
        }

        return;
    }

    M_err( "fli_calc_slider_size", "Bad slider type:%d", ob->type );
}


/***************************************
 ***************************************/

void
fli_draw_slider( FL_OBJECT  * ob,
                 FL_COLOR     col1,
                 FL_COLOR     col2  FL_UNUSED_ARG,
                 const char * str,
                 int          d )
{
    FLI_SLIDER_SPEC *sp = ob->spec;
    FL_COORD x = ob->x + sp->x,
             y = ob->y + sp->y,
             w = sp->w,
             h = sp->h;
    int vert = IS_VSLIDER( ob ),
        base = ob->type & ~ ( FL_HOR_FLAG | FL_SCROLL_FLAG ),
        state = ob->active ? 0 : MQ_STYLE_DISABLED,
        bar = ! IS_SCROLLBAR( ob ) && ( base == FL_VERT_FILL_SLIDER
                                        || base == FL_VERT_PROGRESS_BAR ),
        text = ob->label && *ob->label && fl_is_inside_lalign( ob->align );
    FL_OBJECT *p = ob->parent;
    FL_Coord xsl,
             ysl,
             hsl,
             wsl;
    FLI_SCROLLBAR_KNOB knob;
    MqButton *b;
    double f;

    fli_calc_slider_size( ob, &knob );

    xsl = ob->x + sp->x + knob.x;
    ysl = ob->y + sp->y + knob.y;
    wsl = knob.w;
    hsl = knob.h;

    /* motif-on-qt: always Qt's. A scroll bar is one Qt scroll bar with the
       thumb where XForms has its knob (scrollbar.c), a browser slider one
       without arrows; plain and nice sliders are Qt sliders, fill sliders
       and progress bars Qt progress bars. They are painted in Qt's style
       where xfq_btn.c says so. */

    if ( IS_SCROLLBAR( ob ) && p && p->objclass == FL_SCROLLBAR )
    {
        /* the bar in the slider's coordinates: it is drawn into a
           pixmap of its own (ob->x is 0 then, flpixmap->x the real
           position); the buttons draw their ends of the bar */

        FL_Coord rx = ob->flpixmap && ob->flpixmap->win ? ob->flpixmap->x : ob->x,
                 ry = ob->flpixmap && ob->flpixmap->win ? ob->flpixmap->y : ob->y,
                 bx = ob->x - ( rx - p->x ),
                 by = ob->y - ( ry - p->y );

        if ( ! xfq_scrollbar( p ) && d & ( FLI_SLIDER_BOX | FLI_SLIDER_KNOB ) )
            mq_style_draw_scrollbar( flx->display, flx->win, flx->gc,
                                     bx, by, p->w, p->h, vert,
                                     vert ? ysl - by : xsl - bx,
                                     vert ? hsl : wsl, 0, state );
        return;
    }

    b = xfq_btn( ob, text && ( ! bar || ! xfq_plain_label( ob )
                               || ! fl_is_center_lalign( ob->align ) ) ? -1
                     : bar ? MQ_BUTTON_PROGRESS
                     : IS_SCROLLBAR( ob ) || base == FL_VERT_BROWSER_SLIDER ? MQ_BUTTON_SCROLLBAR
                     : MQ_BUTTON_SLIDER );
    fl_draw_box( FL_FLAT_BOX, x, y, w, h, col1, 0 );

    if ( IS_SCROLLBAR( ob ) || base == FL_VERT_BROWSER_SLIDER )
    {
        if ( b )
        {
            /* (without arrows first: where the thumb is depends on it) */
            xfq_btn_show( ob, b, MQ_BUTTON_NO_ARROWS, x, y, w, h );
            mq_button_set_scrollbar( b, vert, vert ? ysl - y : xsl - x, vert ? hsl : wsl,
                                     fli_int.pushobj == ob && ! sp->mouse_off_knob ?
                                     MQ_SCROLL_THUMB : 0 );
            return;
        }
        mq_style_draw_scrollbar( flx->display, flx->win, flx->gc, x, y, w, h, vert,
                                 vert ? ysl - y : xsl - x, vert ? hsl : wsl, 0, state );
    }
    else if ( bar )
    {
        f = sp->max != sp->min ? ( sp->val - sp->min ) / ( sp->max - sp->min ) : 0;
        f = FL_clamp( f, 0.0, 1.0 );
        if ( b )
        {
            mq_button_set_progress( b, vert, 10000, ( int ) ( f * 10000 ) );
            if ( text )
                xfq_btn_label( ob, b );
            else
                mq_button_set_text( b, "" );
            xfq_btn_show( ob, b, 0, x, y, w, h );
            return;
        }
        mq_style_draw_progress( flx->display, flx->win, flx->gc, x, y, w, h, vert,
                                ( int ) ( f * 10000 ), NULL, state );
    }
    else
    {
        if ( b )
        {
            /* the handle's centre is XForms' knob's */
            int hl = mq_button_slider_handle( b ),
                len = FL_max( ( vert ? h : w ) - hl, 1 ),
                pos = ( vert ? ysl + hsl / 2 - y : xsl + wsl / 2 - x ) - hl / 2;

            pos = FL_clamp( pos, 0, len );
            mq_button_set_slider( b, vert, len, vert ? len - pos : pos, 0 );
            xfq_btn_show( ob, b, fli_int.pushobj == ob ? MQ_BUTTON_DOWN : 0, x, y, w, h );
            return;
        }
        mq_style_draw_slider( flx->display, flx->win, flx->gc, x, y, w, h, vert,
                              vert ? ysl + hsl / 2 - y : xsl + wsl / 2 - x, 0, 0, state );
    }
    if ( str && *str )
        fl_draw_text( FL_ALIGN_CENTER, x, y, w, h, ob->lcol, ob->lstyle, ob->lsize, str );
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
