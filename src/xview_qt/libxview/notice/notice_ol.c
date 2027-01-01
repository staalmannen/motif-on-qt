#ifndef lint
#ifdef sccs
static char     sccsid[] = "@(#)notice_ol.c 1.15 93/06/28";
#endif
#endif

/*
 *	(c) Copyright 1990 Sun Microsystems, Inc. Sun design patents 
 *	pending in the U.S. and foreign countries. See LEGAL_NOTICE 
 *	file for terms of the license.
 */
#include <stdio.h>
#include <sys/types.h>
#include <sys/time.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <xview_private/noticeimpl.h>
#include <olgx/olgx.h>
#include <xview_private/draw_impl.h>
#include <xview_private/pw_impl.h>
#include <xview_private/windowimpl.h>
#include <xview/font.h>
#include <xview/frame.h>
#include <xview/panel.h>
#include <xview/win_input.h>
#include <xview/cms.h>
#include <xview/server.h>

/*
 * motif-on-qt: notices are Qt message boxes (notice_pt.c, notice_set.c), so
 * the notice sub frame, its layout and OPEN LOOK borders are gone; left
 * are the font lookup and the dimension table noticeimpl.h refers to.
 */

Pkg_private int		notice_determine_font();

int			notice_dimensions_init = 1;
Notice_config	Notice_dimensions[] = {
    /* NOTICE_SMALL */
    332, 30, 16, 36, 32, 10, 2, 2, 3, 3, 8,

    /* NOTICE_MEDIUM */
    390, 36, 20, 42, 36, 12, 2, 2, 3, 3, 10,

    /* NOTICE_LARGE */
    448, 42, 24, 50, 40, 14, 2, 2, 3, 3, 12,

    /* NOTICE_EXTRALARGE */
    596, 54, 32, 64, 48, 19, 2, 2, 3, 3, 16,
};

#ifdef  OW_I18N

Pkg_private int
notice_determine_font(client_window, notice)
Xv_Window       client_window;
notice_handle   notice;
{
    Xv_Font     font = NULL;

    if (client_window)
        font = xv_get(client_window, XV_FONT);

    if (font == NULL)
        font = (Xv_Font) xv_find(NULL, FONT,
                                FONT_FAMILY, FONT_FAMILY_DEFAULT,
                                FONT_STYLE, FONT_STYLE_DEFAULT,
                                FONT_SCALE, FONT_SCALE_DEFAULT,
                                NULL);

    if (font == NULL) {
        xv_error(NULL,
            ERROR_STRING,
                XV_MSG("Unable to find \"fixed\" font. (Notice package)"),
        NULL);
        return(XV_ERROR);
    }

    notice->notice_font = font;
    return(XV_OK);
}

#else /*OW_I18N*/

Pkg_private int
notice_determine_font(client_window, notice)
Xv_Window       client_window;
notice_handle 	notice;
{
    Xv_Font         		client_font = (Xv_Font)NULL;
    Xv_Font			default_font = (Xv_Font)NULL;

    /*
     * Get client window font
     */
    if (client_window) {
	client_font = xv_get(client_window, XV_FONT);
	/*
	 * Should try to rescale here
	 */
    }

    if (!client_font) {
	/*
	 * If cannot find client window font, try to find
	 * default font
	 */
        default_font = (Xv_Font) xv_find(client_window, FONT,
	                            FONT_FAMILY, FONT_FAMILY_DEFAULT,
	                            FONT_STYLE, FONT_STYLE_DEFAULT,
	                            FONT_SCALE, FONT_SCALE_DEFAULT,
	                            NULL);

	if (!default_font)  {
	    /*
	     * If cannot find default font, find fixed font
	     */
	    default_font = (Xv_Font) xv_find(client_window, FONT,
	                                FONT_NAME, "fixed",
	                                NULL);

	    /*
	     * If all the above fails, return error code
	     */
	    if (!default_font) {
	        xv_error((Xv_object)NULL,
	                ERROR_STRING,
	        XV_MSG("Unable to find \"fixed\" font."),
	                 ERROR_PKG, NOTICE,
	                NULL);
	        return (XV_ERROR);
	    }
	}

    }

    notice->notice_font = client_font ? client_font : default_font;

    return(XV_OK);

}

#endif  /* OW_I18N */
