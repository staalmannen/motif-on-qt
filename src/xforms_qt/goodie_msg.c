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
 * \file goodie_msg.c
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
#include "private/flvasprintf.h"

/* motif-on-qt: Qt's dialog when the program's Xlib is ours (xfq.h) */
#include "xfq.h"


/*************** Three line messages *******************{*****/

typedef struct
{
    FL_FORM   * form;
    FL_OBJECT * str;
    FL_OBJECT * but;
} FD_msg;



static FD_msg *fd_msg = NULL;


/***************************************
 ***************************************/

void
fl_show_messages( const char *str )
{
    /* motif-on-qt: a Qt message box */
    char b1[ 256 ];
    const char *but = xfq_resource( FLOKLabel, "OK", b1 );

    xfq_message( MQ_MESSAGE_INFORMATION,
                 "Message",
                 str, &but, 1, 0 );
}


/***************************************
 ***************************************/

void
fl_show_messages_f( const char * fmt,
                    ... )
{
    char *buf;

    EXPAND_FORMAT_STRING( buf, fmt );
    fl_show_messages( buf );
    fl_free( buf );
}


/***************************************
 ***************************************/

void
fl_show_message( const char * s1,
                 const char * s2,
                 const char * s3 )
{
    char *buf;
    size_t len;

    len =   ( s1 ? strlen( s1 ) : 0 ) + 1
          + ( s2 ? strlen( s2 ) : 0 ) + 1
          + ( s3 ? strlen( s3 ) : 0 ) + 1;

    if ( len == 3 )
    {
        M_warn( "fl_show_message", "Only NULL or empty strings" );
        return;
    }

    buf = fl_malloc( len );

    fli_snprintf( buf, len, "%s\n%s\n%s",
                  s1 ? s1 : "", s2 ? s2 : "", s3 ? s3 : "" );

    fl_show_messages( buf );

    fl_free( buf );
}


/***************************************
 ***************************************/

void
fl_hide_message( void )
{
    if ( fd_msg )
        fl_trigger_object( fd_msg->but );
    else
        M_warn( "fl_hide_message", "No message box is shown" );
}


/***************************************
 ***************************************/

void
fli_msg_cleanup( void )
{
    fli_safe_free( fd_msg );
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
