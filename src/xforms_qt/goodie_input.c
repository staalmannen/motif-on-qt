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
 * \file goodie_input.c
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
#include <stdlib.h>

/* motif-on-qt: Qt's dialog when the program's Xlib is ours (xfq.h) */
#include "xfq.h"


typedef struct
{
    FL_FORM   * form;
    FL_OBJECT * input;
    FL_OBJECT * cancel;
    FL_OBJECT * clear;
    FL_OBJECT * ok;
} FD_input;




static FD_input *fd_input = NULL;
static char *ret_str = NULL;


/***************************************
 * Asks the user for textual input
 ***************************************/

const char *
fl_show_input( const char *str1,
               const char *defstr )
{

    /* motif-on-qt: a Qt input dialog (NULL if cancelled, as here) */
    char b[ 256 ];
    char *t = xfq_utf8( xfq_resource( FLInputTitle, "Input", b ), -1, -1 ),
         *l = xfq_utf8( str1, -1, -1 ),
         *d = xfq_utf8( defstr, -1, -1 ),
         *r;

    fli_safe_free( ret_str );
    r = mq_input_dialog( flx->display, None, t, l, d, 0 );
    if ( r )
        ret_str = fl_strdup( r );
    free( r );
    free( t );
    free( l );
    free( d );
    return ret_str;
}


/***************************************
 ***************************************/

void
fl_hide_input( void )
{
    if ( fd_input )
        fl_trigger_object( fd_input->cancel );
    else
        M_warn( "fl_hide_input", "No input box is shown" );
}


/***************************************
 ***************************************/

void
fli_input_cleanup( void )
{
    fli_safe_free( fd_input );
    fli_safe_free( ret_str );
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
