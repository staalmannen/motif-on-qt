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


#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "include/forms.h"
#include <stdlib.h>
#include "flinternal.h"

/* motif-on-qt: Qt's colour dialog (xfq.h) */
#include "xfq.h"




#define RED        0
#define GREEN      1
#define BLUE       2






/***************************************
 * Function to be called by the users to have the color chooser displayed.
 * The first argument is a (const) array of RGB values to the used at
 * the start and can be a NULL pointer (in which case white is used
 * as the initial color). The second is an array of three ints used for
 * returning RFB values of the selected color. The function returns 1
 * on success and 0 when the user aborts selecting a color.
 ***************************************/

int
fl_show_color_chooser( const int * rgb_in,
                       int       * rgb_out )
{
    int i;

    /* Check that we have a non-NULL pointer for returning the selected
       color */

    if ( rgb_out == NULL )
    {
        M_err( "fl_show_color_chooser",
               "Argument for returning selected color is a NULL pointer" );
        return 0;
    }

    /* motif-on-qt: Qt's colour dialog, starting at the same colour */

    unsigned char rgba[ 4 ] = { 255, 255, 255, 255 };

    if ( rgb_in )
        for ( i = RED; i <= BLUE; i++ )
            rgba[ i - RED ] = FL_clamp( rgb_in[ i ], 0, 255 );
    if ( ! mq_color_dialog( flx->display, None, "Color Chooser", rgba, 0 ) )
        return 0;
    for ( i = RED; i <= BLUE; i++ )
        rgb_out[ i ] = rgba[ i - RED ];
    return 1;
}   


/*
 * Local variables:
 * tab-width: 4
 * indent-tabs-mode: nil
 * End:
 */
