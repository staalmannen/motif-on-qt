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
 * \file goodie_yesno.c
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
#include <ctype.h>

/* motif-on-qt: Qt's dialog when the program's Xlib is ours (xfq.h) */
#include "xfq.h"


/************* Ask yes/no question **********************{****/

typedef struct
{
    FL_FORM   * form;
    FL_OBJECT * str;
    FL_OBJECT * yes;
    FL_OBJECT * no;
} FD_yesno;



static FD_yesno *fd_yesno = NULL;
static int default_ans;


/***************************************
 * Shows a question with two buttons, yes and no
 ***************************************/

int
fl_show_question( const char * str,
                  int          ans )
{
    int k = 0;

    /* motif-on-qt: a Qt question box; ans says which button Return presses */
    char b1[ 256 ], b2[ 256 ], b3[ 256 ];
    const char *but[ 2 ];

    but[ 0 ] = xfq_resource( FLQuestionYesLabel, "Yes", b1 );
    but[ 1 ] = xfq_resource( FLQuestionNoLabel, "No", b2 );
    k = xfq_message( MQ_MESSAGE_QUESTION,
                     xfq_resource( FLQuestionTitle, "Question", b3 ),
                     str, but, 2, ans == 1 ? 0 : ans == 0 ? 1 : -1 );
    return k < 0 ? ans == 1 : k == 0;
}


/***************************************
 ***************************************/

void
fl_hide_question( void )
{
    if ( fd_yesno )
        fl_trigger_object( default_ans == 1 ? fd_yesno->yes : fd_yesno->no );
    else
        M_warn( "fl_hide_question", "No question box is shown" );
}


/***************************************
 ***************************************/

void
fli_question_cleanup( void )
{
    fli_safe_free( fd_yesno );
}


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
