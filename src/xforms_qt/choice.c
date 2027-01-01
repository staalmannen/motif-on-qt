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
 * \file choice.c
 *
 *  This file is part of the XForms library package.
 *  Copyright (c) 1996-2002  T.C. Zhao and Mark Overmars
 *  All rights reserved.
 *
 * FL_CHOICE class
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "include/forms.h"
#include "flinternal.h"
#include "private/pchoice.h"
#include "private/flvasprintf.h"
#include <string.h>
#include <stdlib.h>

/* motif-on-qt: Qt's combo boxes (xfq.h) */
#include "xfq.h"
#include "xfq_btn.h"


#define NO_TITLE_MASK      1
#define ALIGN_BOTTOM_MASK  2



/***************************************
 ***************************************/

static void
free_choice( FLI_CHOICE_SPEC * sp )
{
    int i;

    for ( i = 1; i <= FL_CHOICE_MAXITEMS; i++ )
    {
        if ( sp->items[ i ] )
            fli_safe_free( sp->items[ i ] );
        if ( sp->shortcut[ i ] )
            fli_safe_free( sp->shortcut[ i ] );
    }
}


/***************************************
 * motif-on-qt: an item's text ("%%" is a '%') and what its type flags ask
 * for: *line a line under it, *grey; returns 0 if it has any other flags
 * (the text ends there). Free with fl_free().
 ***************************************/

static int
item_text( const char * s,
           char      ** text,
           int        * line,
           int        * grey )
{
    char *o = *text = fl_malloc( strlen( s ) + 1 );
    int ok = 1;

    *grey = 0;
    *line = *s == '\010';
    for ( s += *line; ok && *s; s++ )
        if ( *s != '%' )
            *o++ = *s;
        else if ( *++s == '%' )
            *o++ = '%';
        else if ( *s == 'l' )
            *line = 1;
        else if ( *s == 'd' )
            *grey = 1;
        else
            ok = 0;
    *o = '\0';
    return ok;
}


/***************************************
 * motif-on-qt: every choice is a Qt combo box showing the item, and its
 * list opens from do_pup() (painted in Qt's style where xfq_btn.c says so)
 ***************************************/

static void
draw_choice( FL_OBJECT * ob )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    MqButton *b = xfq_btn( ob, MQ_BUTTON_SELECT );
    char *t = NULL;
    int line,
        grey;

    if ( sp->val > 0 && sp->val <= sp->numitems )
        item_text( sp->items[ sp->val ], &t, &line, &grey );

    if ( b )
    {
        char *u = xfq_utf8( t, -1, -1 );

        xfq_btn_font( ob, b, sp->fontstyle, sp->fontsize );
        mq_button_set_text( b, u );
        mq_button_set_color( b, ob->col2 == FL_BLACK ? -1 : xfq_rgb( ob->col2 ) );
        mq_button_set_background( b, xfq_rgb( ob->col1 ) );
        xfq_btn_show( ob, b, sp->align & FL_ALIGN_RIGHT ? MQ_BUTTON_RIGHT : 0,
                      ob->x, ob->y, ob->w, ob->h );
        free( u );
    }
    else
    {
        int rx, ry, rw, rh;

        xfq_draw( MQ_STYLE_COMBO, ( ob->belowmouse ? MQ_STYLE_HOVER : 0 )
                                  | ( ob->active ? 0 : MQ_STYLE_DISABLED ),
                  ob->x, ob->y, ob->w, ob->h, xfq_rgb( ob->col1 ) );
        mq_style_combo_text_rect( ob->x, ob->y, ob->w, ob->h, &rx, &ry, &rw, &rh );
        fl_set_text_clipping( rx, ry, rw, rh );
        fl_draw_text( sp->align, rx, ry, rw, rh, ob->col2, sp->fontstyle,
                      sp->fontsize, t ? t : "" );
        fl_unset_text_clipping( );
    }

    fl_draw_text_beside( ob->align, ob->x, ob->y, ob->w, ob->h, ob->lcol,
                         ob->lstyle, ob->lsize, ob->label );
    fli_safe_free( t );
}


/***************************************
 * Due to grayout, need to find out which one is valid
 ***************************************/

static int
set_next_entry( FLI_CHOICE_SPEC * sp,
                int               dir )
{
    int target = 0;
    int min = 1,
        max = sp->numitems;

    if ( sp->numitems == 0 )
        return -1;

    while ( sp->mode[ min ] & FL_PUP_GREY && min < max )
        min++;

    while ( sp->mode[ max ] & FL_PUP_GREY && max > min )
        max--;

    if ( min == max )
        return -1;

    if ( dir > 0 )
    {
        target = sp->val + 1;
        if ( target > max )
            target = min;
    }
    else if ( dir < 0 )
    {
        target = sp->val - 1;
        if ( target < min )
            target = max;
    }

    for ( ; target >= min && target <= max; target += dir )
        if ( ! ( sp->mode[ target ] & FL_PUP_GREY ) )
            return sp->val = target;

    M_err( "set_next_entry", "No valid entries" );
    return -1;
}


/***************************************
 * motif-on-qt: opens the combo box's list, returns the item picked or -1;
 * 0 if an item is more than a list shows (check marks, callbacks ...)
 ***************************************/

static int
do_list( FL_OBJECT * ob )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    MqButton *b = xfq_btn( ob, MQ_BUTTON_SELECT );
    MqListItem *it;
    int *val,
        n = 0,
        current = -1,
        ok = b != NULL,
        i,
        r;

    it = fl_calloc( 2 * sp->numitems, sizeof *it );
    val = fl_calloc( 2 * sp->numitems, sizeof *val );

    for ( i = 1; ok && i <= sp->numitems; i++ )
    {
        char *t;
        int line,
            grey;

        ok =    item_text( sp->items[ i ], &t, &line, &grey )
             && ! ( sp->mode[ i ] & ~ FL_PUP_GREY );
        grey |= sp->mode[ i ] & FL_PUP_GREY;

        if ( i == sp->val )
            current = n;
        it[ n ].text = xfq_utf8( t, -1, -1 );
        it[ n ].flags = grey ? MQ_ITEM_DISABLED : 0;
        val[ n++ ] = i;
        if ( line && i < sp->numitems )
            it[ n++ ].flags = MQ_ITEM_SEPARATOR;
        fl_free( t );
    }

    r = ok ? mq_button_popup( b, it, n, current ) : -1;
    r = ! ok ? 0 : r < 0 || ! val[ r ] ? -1 : val[ r ];
    for ( i = 0; i < n; i++ )
        free( ( char * ) it[ i ].text );
    fl_free( it );
    fl_free( val );
    return r;
}


/***************************************
 ***************************************/

static int
do_pup( FL_OBJECT * ob )
{
    int popup_id;
    FLI_CHOICE_SPEC *sp = ob->spec;
    int i,
        val;

    if ( ( val = do_list( ob ) ) )
    {
        if ( val > 0 )
        {
            sp->val = val;
            fl_redraw_object( ob );
        }
        return val;
    }

    popup_id = fl_newpup( FL_ObjWin( ob ) );

    /* Fake a title */

    if (    ob->label
         && ob->label[ 0 ]
         && ob->type != FL_DROPLIST_CHOICE
         && ! ( sp->no_title & NO_TITLE_MASK ) )
    {
        char *t = fl_malloc( strlen( ob->label ) + 3 );

        strcpy( t, ob->label );
        strcat( t, "%t" );
        fl_addtopup( popup_id, t );
        fl_free( t );
    }

    for ( i = 1; i <= sp->numitems; i++ )
    {
        fl_addtopup( popup_id, sp->items[ i ] );

        if ( sp->modechange[ i ] || sp->mode[ i ] != FL_PUP_NONE )
        {
            fl_setpup( popup_id, i, sp->mode[ i ] );
            sp->modechange[ i ] = 0;
        }

        fl_setpup_shortcut( popup_id, i, sp->shortcut[ i ] );
    }

    fl_setpup_shadow( popup_id, ob->type != FL_DROPLIST_CHOICE );
    fl_setpup_selection( popup_id, sp->val );

    fl_setpup_softedge( popup_id, ob->bw < 0 );

    /* motif-on-qt: a menu opens under the box, or above it */

    if ( sp->no_title & ALIGN_BOTTOM_MASK )
    {
        fl_setpup_position( ob->form->x + ob->x, ob->form->y + ob->y );
        fl_setpup_align_bottom( );
    }
    else
        fl_setpup_position( ob->form->x + ob->x, ob->form->y + ob->y + ob->h );

    val = fl_dopup( popup_id );

    if ( val > 0 )
    {
        sp->mode[ val ] = fl_getpup_mode( popup_id, val );
        sp->modechange[ val ] = 1;
        sp->val = val;
    }

    fl_freepup( popup_id );
    return val;
}


/***************************************
 * Handles an event, returns whether value has changed.
 ***************************************/

static int
handle_choice( FL_OBJECT * ob,
               int         event,
               FL_Coord    mx  FL_UNUSED_ARG,
               FL_Coord    my  FL_UNUSED_ARG,
               int         key,
               void *      ev   FL_UNUSED_ARG )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    int val;
    int ret = FL_RETURN_NONE;

#if FL_DEBUG >= ML_DEBUG
    M_info2( "handle_choice", fli_event_name( event ) );
#endif

    switch ( event )
    {
        case FL_ATTRIB :
            /* always force outside alignment */

            ob->align = fl_to_outside_lalign( ob->align );
            break;

        case FL_DRAW:
            draw_choice( ob );
            break;

        case FL_DRAWLABEL:
            fl_draw_text_beside( ob->align, ob->x, ob->y, ob->w, ob->h,
                                 ob->lcol, ob->lstyle, ob->lsize, ob->label );
            break;

        case FL_PUSH:
            if ( key == FL_MBUTTON2 || key == FL_MBUTTON3 )
            {
                sp->counter = 0;
                val = set_next_entry( sp, key == FL_MBUTTON3 ? 1 : -1 );
                sp->pushed = 0;
                fl_redraw_object( ob );
                if ( val > 0 )
                    ret |= FL_RETURN_CHANGED;
                break;
            }

            if ( key != FL_MBUTTON1 || sp->numitems == 0 )
                break;

            /* motif-on-qt: a drop list opens as the others do */

            if ( do_pup( ob ) > 0 )
                ret |= ob->type != FL_DROPLIST_CHOICE ? FL_RETURN_CHANGED
                       : FL_RETURN_CHANGED | FL_RETURN_END;
            break;

        case FL_UPDATE:
            if (    ( key == FL_MBUTTON2 || key == FL_MBUTTON3 )
                 && ++sp->counter % 15 == 0 )
            {
                sp->counter = 0;
                val = set_next_entry( sp, key == FL_MBUTTON3 ? 1 : -1 );
                sp->pushed = 0;
                fl_redraw_object( ob );
                if ( val > 0 )
                    ret |= FL_RETURN_CHANGED;
            }
            break;

        case FL_RELEASE:
            if ( sp->numitems == 0 )
                break;

            if (    key == FL_MBUTTON4
                 || key == FL_MBUTTON5 )
            {
                val = set_next_entry( sp, key == FL_MBUTTON5 ? 1 : -1 );
                sp->pushed = 0;
                fl_redraw_object( ob );
                if ( val > 0 )
                    ret |= FL_RETURN_CHANGED | FL_RETURN_END;
                break;
            }

            break;

        case FL_LEAVE:
            fl_redraw_object( ob );
            break;

        case FL_ENTER:
            if ( sp->numitems == 0 )
                break;

            fl_redraw_object( ob );
            break;

        case FL_SHORTCUT:
            if ( sp->numitems == 0 )
                break;

            val = do_pup( ob );
            fl_redraw_object( ob );
            if ( val > 0 )
                ret |= FL_RETURN_CHANGED | FL_RETURN_END;
            break;

        case FL_FREEMEM:
            xfq_btn_forget( ob );       /* motif-on-qt */
            free_choice( ob->spec );
            fl_free( ob->spec );
            break;
    }

    return ret;
}


/***************************************
 * Creates an object
 ***************************************/

FL_OBJECT *
fl_create_choice( int          type,
                  FL_Coord     x,
                  FL_Coord     y,
                  FL_Coord     w,
                  FL_Coord     h,
                  const char * label )
{
    FL_OBJECT *obj;
    int i;
    FLI_CHOICE_SPEC *sp;

    obj = fl_make_object( FL_CHOICE, type, x, y, w, h, label, handle_choice );

    obj->boxtype     = type == FL_NORMAL_CHOICE2 ? FL_UP_BOX : FL_CHOICE_BOXTYPE;
    obj->col1        = FL_CHOICE_COL1;
    obj->col2        = FL_CHOICE_COL2;
    obj->lcol        = FL_CHOICE_LCOL;
    obj->align       = FL_CHOICE_ALIGN;
    obj->want_update = 1;
    obj->spec = sp   = fl_calloc( 1, sizeof *sp );

    sp->fontsize  = fli_cntl.choiceFontSize ?
                    fli_cntl.choiceFontSize : FL_DEFAULT_SIZE;
    sp->fontstyle = FL_NORMAL_STYLE;
    sp->align     = FL_ALIGN_CENTER;

    for ( i = 0; i <= FL_CHOICE_MAXITEMS; i++ )
    {
        sp->items[ i ] = NULL;
        sp->shortcut[ i ] = NULL;
    }

    fl_set_object_return( obj, FL_RETURN_CHANGED );

    return obj;
}


/***************************************
 * Adds an object
 ***************************************/

FL_OBJECT *
fl_add_choice( int          type,
               FL_Coord     x,
               FL_Coord     y,
               FL_Coord     w,
               FL_Coord     h,
               const char * l )
{
    FL_OBJECT *ob;

    ob = fl_create_choice( type, x, y, w, h, l );
    fl_add_object( fl_current_form, ob );
    return ob;
}


/***************************************
 * Clears the choice object
 ***************************************/

void
fl_clear_choice( FL_OBJECT * ob )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

#if FL_DEBUG >= ML_ERR
    if ( ! IsValidClass( ob, FL_CHOICE ) )
    {
        M_err( "fl_clear_choice", "%s is not choice class",
               ob ? ob->label : "" );
        return;
    }
#endif

    free_choice( sp );

    sp->val = 0;
    sp->numitems = 0;
    fl_redraw_object( ob );
}


/***************************************
 * Add a single choice item
 ***************************************/

static void
addto_choice( FL_OBJECT *  ob,
              const char * str )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( sp->numitems >= FL_CHOICE_MAXITEMS )
        return;

    sp->items[ ++sp->numitems ] = fl_strdup( str );

    sp->shortcut[ sp->numitems ] = fl_strdup( "" );

    sp->mode[ sp->numitems ] = FL_PUP_NONE;
    sp->modechange[ sp->numitems ] = 0;

    if ( sp->val == 0 )
    {
        sp->val = 1;
        fl_redraw_object( ob );
    }
}


/***************************************
 * User interface routine.
 ***************************************/

int
fl_addto_choice( FL_OBJECT *  ob,
                 const char * str )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    char *t,
         *c;

#if FL_DEBUG >= ML_ERR
    if ( ! IsValidClass( ob, FL_CHOICE ) )
    {
        M_err( "fl_addto_choice", "%s is not choice class",
               ob ? ob->label : "" );
        return 0;
    }
#endif

    if ( sp->numitems >= FL_CHOICE_MAXITEMS )
        return sp->numitems;

    /* Split up string at '|' chars and create an entry for each part */

    t = fl_strdup( str );

    for ( c = strtok( t, "|" );
          c && sp->numitems < FL_CHOICE_MAXITEMS;
          c = strtok( NULL, "|" ) )
        addto_choice( ob, c );

    if ( t )
        fl_free( t );

    return sp->numitems;
}


/***************************************
 ***************************************/

int
fl_addto_choice_f( FL_OBJECT *  ob,
                   const char * fmt,
                   ... )
{
    int n;
    char *buf;

    EXPAND_FORMAT_STRING( buf, fmt );
    n = fl_addto_choice( ob, buf );
    fl_free( buf );
    return n;
}


/***************************************
 * Replaces a line to the choice item.
 ***************************************/

void
fl_replace_choice( FL_OBJECT *  ob,
                   int          numb,
                   const char * str )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( numb < 1 || numb > sp->numitems )
        return;

    if ( sp->items[ numb ] )
        fl_free( sp->items[ numb ] );
    sp->items[ numb ] = fl_strdup( str );

    if ( sp->val == numb )
        fl_redraw_object( ob );
}


/***************************************
 ***************************************/

void
fl_replace_choice_f( FL_OBJECT *  ob,
                     int          numb,
                     const char * fmt,
                     ... )
{
    char *buf;

    EXPAND_FORMAT_STRING( buf, fmt );
    fl_replace_choice( ob, numb, buf );
    fl_free( buf );
}


/***************************************
 * Removes a line from the choice item.
 ***************************************/

void
fl_delete_choice( FL_OBJECT * ob,
                  int         numb )
{
    int i;
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( numb < 1 || numb > sp->numitems )
        return;

    if ( sp->items[ numb ] )
        fl_free( sp->items[ numb ] );
    if ( sp->shortcut[ numb ] )
        fl_free( sp->shortcut[ numb ] );

    for ( i = numb; i < sp->numitems; i++ )
    {
        sp->items[ i ] = sp->items[ i + 1 ];
        sp->shortcut[ i ] = sp->shortcut[ i + 1 ];
    }

    sp->items[ sp->numitems ] = NULL;
    sp->shortcut[ sp->numitems ] = NULL;
    sp->numitems--;

    if ( sp->val == numb )
    {
        if ( sp->val > sp->numitems )
            sp->val = sp->numitems;
        fl_redraw_object( ob );
    }
    else if ( sp->val > numb )
        sp->val--;
}


/***************************************
 * Sets the number of the choice.
 ***************************************/

void
fl_set_choice( FL_OBJECT * ob,
               int         choice )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if (    choice < 1
         || choice > sp->numitems
         || sp->mode[ choice ] & FL_PUP_GREY )
        sp->val = 0;
    else
        sp->val = choice;
    fl_redraw_object( ob );
}


/***************************************
 * Similar to set_choice, except we use txt
 ***************************************/

void
fl_set_choice_text( FL_OBJECT *  ob,
                    const char * txt )
{
    FLI_CHOICE_SPEC *sp;
    int i;

#if FL_DEBUG >= ML_ERR
    if ( ! IsValidClass( ob, FL_CHOICE ) )
    {
        M_err( "fl_set_choice_text", "%s not choice class",
               ob ? ob->label : "" );
        return;
    }
#endif
    sp = ob->spec;

    for ( i = 1; i <= sp->numitems; i++ )
        if ( strcmp( txt, sp->items[ i ] ) == 0 )
        {
            fl_set_choice( ob, i );
            return;
        }

    M_err( "fl_set_choice_text", "%s not found", txt );
}


/***************************************
 ***************************************/

void
fl_set_choice_text_f( FL_OBJECT *  ob,
                      const char * fmt,
                      ... )
{
    char *buf;

    EXPAND_FORMAT_STRING( buf, fmt );
    fl_set_choice_text( ob, buf );
    fl_free( buf );
}


/***************************************
 ***************************************/

int
fl_get_choice_item_mode( FL_OBJECT *  ob,
                         int          item )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( item < 1 || item > sp->numitems )
    {
        M_err( "fl_get_choice_item_mode", "Bad item index %d", item );
        return -1;
    }

    return sp->mode[ item ];
}



/***************************************
 * Set the mode of an item in a choice object
 ***************************************/

void
fl_set_choice_item_mode( FL_OBJECT *  ob,
                         int          item,
                         unsigned int mode )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( item < 1 || item > sp->numitems )
    {
        M_err( "fl_set_choice_item_mode", "Bad item index %d", item );
        return;
    }

    sp->mode[ item ] = mode;
    sp->modechange[ item ] = 1;
}


/***************************************
 ***************************************/

void
fl_set_choice_item_shortcut( FL_OBJECT *  ob,
                             int          item,
                             const char * sc )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( item < 1 || item > sp->numitems )
    {
        M_err( "fl_set_choice_item_shortcut", "Bad item index %d", item );
        return;
    }

    if ( sp->shortcut[ item ] )
        fl_free( sp->shortcut[ item ] );

    sp->shortcut[ item ] = fl_strdup( sc ? sc : "" );
}


/***************************************
 * Returns the number of the choice.
 ***************************************/

int
fl_get_choice( FL_OBJECT * ob )
{
#if FL_DEBUG >= ML_ERR
    if ( ! IsValidClass( ob, FL_CHOICE ) )
    {
        M_err( "fl_get_choice", "%s is not choice class", ob ? ob->label : "" );
        return 0;
    }
#endif

    return ( ( FLI_CHOICE_SPEC * ) ob->spec )->val;
}


/***************************************
 ***************************************/

int
fl_get_choice_maxitems( FL_OBJECT * ob )
{
    return ( ( FLI_CHOICE_SPEC * ) ob->spec )->numitems;
}


/***************************************
 * Returns the text of the choice.
 ***************************************/

const char *
fl_get_choice_text( FL_OBJECT * ob )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

#if FL_DEBUG >= ML_ERR
    if ( ! IsValidClass( ob, FL_CHOICE ) )
    {
        M_err( "fl_get_choice_text", "%s is not choice class",
               ob ? ob->label : "" );
        return 0;
    }
#endif

    if ( sp->val == 0 )
        return NULL;
    return sp->items[ sp->val ];
}


/***************************************
 ***************************************/

const char *
fl_get_choice_item_text( FL_OBJECT * ob,
                         int         n )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( n < 1 || n > sp->numitems )
        return NULL;

    return sp->items[ n ];
}


/***************************************
 * Sets the font size inside the choice.
 ***************************************/

void
fl_set_choice_fontsize( FL_OBJECT * ob,
                        int         size )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( sp->fontsize != size )
    {
        sp->fontsize = size;
        fl_redraw_object( ob );
    }
}


/***************************************
 * Sets the font style inside the choice.
 ***************************************/

void
fl_set_choice_fontstyle( FL_OBJECT * ob,
                         int         style )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( sp->fontstyle != style )
    {
        sp->fontstyle = style;
        fl_redraw_object( ob );
    }
}


/***************************************
 ***************************************/

void
fl_set_choice_align( FL_OBJECT * ob,
                     int         align )
{
    FLI_CHOICE_SPEC *sp = ob->spec;

    if ( sp->align != align )
    {
        sp->align = align;
        fl_redraw_object( ob );
    }
}


/***************************************
 ***************************************/

int
fl_set_choice_entries(FL_OBJECT * ob, FL_PUP_ENTRY * ent )
{
    int i,
        k;

    fl_clear_choice( ob );

    for ( k = 0; ent && ent->text; ent++, k++ )
    {
        i = fl_addto_choice( ob, ent->text );
        if ( ent->mode == FL_PUP_GRAY )
            fl_set_choice_item_mode( ob, i, ent->mode );
        if ( ent->shortcut && *ent->shortcut )
            fl_set_choice_item_shortcut( ob, i, ent->shortcut );
    }

    return k;
}


/***************************************
 ***************************************/

int
fl_set_choice_notitle( FL_OBJECT * ob,
                       int         n )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    int old = sp->no_title & NO_TITLE_MASK ? 1 : 0;

    if ( n )
        sp->no_title |= NO_TITLE_MASK;
    else
        sp->no_title &= ~ NO_TITLE_MASK;

    return old;
}


/***************************************
 ***************************************/

int
fl_set_choice_align_bottom( FL_OBJECT * ob,
                            int         n )
{
    FLI_CHOICE_SPEC *sp = ob->spec;
    int old = sp->no_title & ALIGN_BOTTOM_MASK ? 1 : 0;

    if ( n )
        sp->no_title |= ALIGN_BOTTOM_MASK;
    else
        sp->no_title &= ~ ALIGN_BOTTOM_MASK;

    return old;
}




/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
