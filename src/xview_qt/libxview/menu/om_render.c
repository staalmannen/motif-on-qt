#ifndef lint
#ifdef sccs
static char     sccsid[] = "@(#)om_render.c 20.176 93/06/28";
#endif
#endif

/*
 *	(c) Copyright 1989 Sun Microsystems, Inc. Sun design patents 
 *	pending in the U.S. and foreign countries. See LEGAL_NOTICE 
 *	file for terms of the license.
 */

/*
 * motif-on-qt: menus are Qt menus (om_public.c's menu_show), so XView's
 * menu windows, their painting, pointer tracking, pullright submenus and
 * shadows are gone. What is left of om_render.c is the item size
 * computation om_set.c still calls (MENU_ITEM images, accelerators).
 */
#include <sys/types.h>
#include <sys/time.h>
#include <stdio.h>
#include <fcntl.h>

#include <pixrect/pixrect.h>
#include <pixrect/pr_util.h>

#ifdef __STDC__ 
#ifndef CAT
#define CAT(a,b)        a ## b 
#endif 
#endif
#include <pixrect/memvar.h>

#include <xview/rect.h>
#include <xview/rectlist.h>
#include <xview/font.h>
#include <xview/notify.h>
#include <xview/panel.h>
#include <xview/pixwin.h>
#include <xview/server.h>
#include <xview/window.h>
#include <xview/win_input.h>
#include <xview/win_struct.h>
#include <xview_private/windowimpl.h>


#include <X11/Xlib.h>
#include <xview_private/draw_impl.h>

#include <xview_private/om_impl.h>


Pkg_private int menu_image_compute_size();
Pkg_private int compute_item_size();
static int      compute_dimensions();

#define WALKMENU_BORDER(m)	\
	((m->class == MENU_CHOICE || \
	  m->class == MENU_TOGGLE) ? 6 : 2)	/* Width of menu border */
#define SCREEN_MARGIN   10
#define TEXT_LEDGE_HEIGHT 2
#define MENU_TITLE_MARGIN 3

/*
 * Compute max item size.  Only zero sized items have to be recomputed
 * The call_gen_proc parameter was added for menu accelerators.
 * We need to call this function more than once for the same menu.
 * The call_gen_proc parameter prevents us from calling the menu
 * item's gen proc more than once.
 */
Pkg_private int
compute_item_size(menu, std_image, status, call_gen_proc)
    Xv_menu_info   *menu;
    struct image   *std_image;
    int		   *status;	/* output parameter */
    int		   call_gen_proc;
{
    register int    width, height, nitems, recompute;
    register Xv_menu_item_info *mi, **mip;
    int             font_size;
    int             gen_items = FALSE;
    struct image   *im;
    int             margin;
    struct pr_size  max_button_size;
    int		    pushpin_height;

    nitems = menu->nitems;
    width = height = max_button_size.x = max_button_size.y = 0;
    recompute = std_image->width == 0;

    /*
     * This causes the menu to shrink around the items. When the std_image is
     * available at the client interface zeroing the size of std_image should
     * be rethought.
     */
    std_image->width = std_image->height = 0;

    switch (menu->class) {
      case MENU_COMMAND:
      case MENU_CHOICE:
	margin = 0;
	break;
      case MENU_TOGGLE:
	font_size = (int) xv_get(menu->default_image.font, FONT_SIZE);
	if (font_size >= 32)
	    margin = 12;
	else if (font_size >= 24)
	    margin = 10;
	else if (font_size >= 19)
	    margin = 7;
	else if (font_size >= 14)
	    margin = 6;
	else
	    margin = 4;
	break;
    }
    std_image->margin = margin;

    /* Compute max size if any of the items have changed */
    for (mip = menu->item_list; nitems--; mip++) {
	char	*tmp;

	mi = *mip;
	mi->parent = menu;

        /* ACC_XVIEW */
	/*
	 * ISA: Skip if title item, but std_image passed is not label
	 */
	if (mi->title && (std_image->image_type != LABEL)) {
	    continue;
	}
	if(mi->pullright  || mi->mark_type & OLGX_DIAMOND_MARK)
		menu->menu_mark = 1;

	if (std_image->image_type == QUALIFIER){
#ifdef OW_I18N
		_xv_use_pswcs_value_nodup(&mi->qual_image.string);
		if (!mi->qual_image.string.pswcs.value) {
#else
		if (mi->qual_image.string == (char *)NULL){
#endif /* OW_I18N */
			mi->qual_image.width = 0;
			continue;
		}
		im = &mi->qual_image;
	}
	if (std_image->image_type == KEY){
#ifdef OW_I18N
		_xv_use_pswcs_value_nodup(&mi->key_image.string);
		if (!mi->key_image.string.pswcs.value) {
#else
		if (mi->key_image.string == (char *)NULL){
#endif /* OW_I18N */
			mi->key_image.width = 0;
			continue;
		}
		im = &mi->key_image;
	}
	if(std_image->image_type == LABEL)
		im = &mi->image;
        /* ACC_XVIEW */


	im->margin = margin;

	/*
	 * Call menu item's gen proc if call_gen_proc set and gen proc exists
	 */
	if (call_gen_proc && mi->gen_proc) {
	    *mip = mi = MENU_ITEM_PRIVATE(
		       (mi->gen_proc) (MENU_ITEM_PUBLIC(mi), MENU_DISPLAY));
	    gen_items = TRUE;
	}
	if (recompute)
	    /* Force the image size to be recomputed */
	    im->width = 0;
	if (im->width == 0) {
	    /* Compute standard image sizes */
	    *status = menu_image_compute_size(menu, im, std_image);
	    if (*status != XV_OK)
		return gen_items;

	    /*
	     * Adjust MENU_COMMAND menu item image sizes to account for
	     * button outlines and vertically centered text.
	     */
        /* ACC_XVIEW */
	    if (im->title && std_image->image_type == LABEL) { /* only do this once */
        /* ACC_XVIEW */
		if (menu->pin) {
		    /* The pushpin is width/2 from the left, and
		     * height/4 from the top.  Leave height/4
		     * as white space on the bottom of the pushpin.
		     */
		    menu->pushpin_left = PushPinOut_Width(menu->ginfo)>>1;
		    menu->pushpin_top = PushPinOut_Height(menu->ginfo)>>2;
		    pushpin_height = (PushPinOut_Height(menu->ginfo)*3)>>1;
		    im->width += 2*PushPinOut_Width(menu->ginfo);
		    if (im->height <= pushpin_height) {
			im->height = im->button_size.y = pushpin_height+1;
		    }
		}
		im->height += TEXT_LEDGE_HEIGHT;
		im->button_size.y += TEXT_LEDGE_HEIGHT;
	    }else if (menu->class == MENU_COMMAND) {
		if (im->svr_im) {
		    im->button_size.x += OLGX_VAR_HEIGHT_BTN_MARGIN;
		    im->button_size.y += OLGX_VAR_HEIGHT_BTN_MARGIN;
		    im->width += OLGX_VAR_HEIGHT_BTN_MARGIN;
		    im->height += OLGX_VAR_HEIGHT_BTN_MARGIN;
		} else {
		    im->button_size.y = Button_Height(menu->ginfo);
		    im->height = im->button_size.y;
		}
		if (mi->pullright) {
		    /* Insure that the height of the menu item is
		     * at least as high as the menu mark.
		     */
		    if (im->height < MenuMark_Height(menu->ginfo))
			im->height = MenuMark_Height(menu->ginfo);
		    if (im->button_size.y < MenuMark_Height(menu->ginfo))
			im->button_size.y = MenuMark_Height(menu->ginfo);
		}
	    } else {
		/*
		 * Adjust height for 3 pixel-wide border, which extends in 1
		 * pixel on each side.
		 */
		im->height += 6;
	    }
	}
	width = imax(im->width, width);
	height = imax(im->height, height);
	max_button_size.x = imax(im->button_size.x, max_button_size.x);
	max_button_size.y = imax(im->button_size.y, max_button_size.y);

    }				/* end of for(each menu item) loop */

    std_image->width = width;
    std_image->height = height;
    std_image->button_size = max_button_size;

    *status = XV_OK;
    return gen_items;
}


/*
 * Compute the dimensions of the menu.
 * menu->ncols > 0 => MENU_NCOLS has been set by application
 * menu->nrows > 0 => MENU_NROWS has been set by application
 * therefore ncols_fixed and nrows_fixed are set
 */
static int
compute_dimensions(menu, iwidth, iheight, rect)
    register Xv_menu_info *menu;
    int             iwidth, iheight;
    register Rect  *rect;
{
    register int    ncols, nrows;
    int		    nitems;
    Xv_object       root_window;
    Rect           *fs_screenrect;
    int             max_height, max_width;
    int             old_ncols, old_nrows;

    root_window = xv_get(menu->group_info->client_window, XV_ROOT);
    fs_screenrect = (Rect *) xv_get(root_window, XV_RECT);

    /* BR# 1092662 */
    ncols = menu->ncols_fixed;
    nrows = menu->nrows_fixed;
    /* BR# 1092662 */
 
                                /* since the title isn't included */
                                /* in calc for rows and cols, */
                                /* ignore it */
    if (menu->item_list[0]->title)
        nitems = menu->nitems - 1;
    else
        nitems = menu->nitems;
 
 
    if (menu->ncols_fixed)      /* cols specified by app */
    {
        if (nitems < ncols)
            ncols = nitems;
        nrows = ((nitems - 1) / ncols) + 1;
    }
    else if (menu->nrows_fixed) /* rows specified by app */
    {
        if (nitems < nrows)
            nrows = nitems;
        ncols = ((nitems - 1) / nrows) + 1;
    }
    else                        /* neither cols or rows have been */
    {                           /* set by app, so fit with maximum */
                                /* no. of rows and minimum no. cols */
        ncols = 1;
        nrows = nitems;
    }


    rect->r_height = (nrows * iheight) + 2 * WALKMENU_BORDER(menu);
    rect->r_width = (ncols * iwidth) + 2 * WALKMENU_BORDER(menu);
    if (menu->item_list[0]->title)
        rect->r_height += iheight;
 
    max_height = fs_screenrect->r_height - SCREEN_MARGIN;
    max_width = fs_screenrect->r_width - SCREEN_MARGIN;
 
    if (menu->ncols_fixed || menu->nrows_fixed)
    {
        while ((rect->r_height > max_height) ||
               (rect->r_width > max_width))
        {
            if (menu->ncols_fixed)
            {
                old_ncols=ncols;
                if (rect->r_width > max_width)
                    ncols--;
                else
                    ncols++;
                nrows = ((nitems - 1) / ncols) + 1;
 
                rect->r_height = (nrows * iheight) + 2 * WALKMENU_BORDER(menu);
                rect->r_width = (ncols * iwidth) + 2 * WALKMENU_BORDER(menu);
                if (menu->item_list[0]->title)
                    rect->r_height += iheight;
 
                /*
                 * if number of cols has decreased and menu width
                 * is less than max width, but it still to tall,
                 * then menu won't fit on screen.
                 */
                if ((ncols < old_ncols) &&
                    (rect->r_width < max_width) &&
                    (rect->r_height > max_height))
                {
                    xv_error(0,
                        ERROR_STRING, XV_MSG("Menu too large for screen"),
                        ERROR_PKG, MENU,
                        0);
                    return FALSE;
                }
            }
            else
            {
                                /* case 1: menu didn't fit cause */
                                /* number of row exceeded max */
                                /* number of rows allowed */
                                /* */
                                /* case 2: menu didn't fit cause */
                                /* number of col exceeded width */
                                /* of screen (ie too many cols */
                old_nrows=nrows;
                if (rect->r_height > max_height)
                    nrows--;
                else
                    nrows++;
                ncols = ((nitems - 1) / nrows) + 1;
 
                rect->r_height = (nrows * iheight) + 2 * WALKMENU_BORDER(menu);
                rect->r_width = (ncols * iwidth) + 2 * WALKMENU_BORDER(menu);
                if (menu->item_list[0]->title)
                    rect->r_height += iheight;
 
                /*
                 * if number of rows has decreased and menu height
                 * is less then max height, but it's still too wide,
                 * then menu won't fit on screen.
                 */
                if ((nrows < old_nrows) &&
                    (rect->r_height < max_height) &&
                    (rect->r_width > max_width))
                {
                    xv_error(0,
                       ERROR_STRING, XV_MSG("Menu too large for screen"),
                       ERROR_PKG, MENU,
                       0);
                    return FALSE;
                }
            }
        }
    }
    else
    {
        while ((rect->r_height > max_height) ||
               (rect->r_width > max_width))
        {
            ncols++;
            nrows = ((nitems - 1) / ncols) + 1;
 
            rect->r_height = (nrows * iheight) + 2 * WALKMENU_BORDER(menu);
            rect->r_width = (ncols * iwidth) + 2 * WALKMENU_BORDER(menu);
            if (menu->item_list[0]->title)
                rect->r_height += iheight;
 
            if (rect->r_width > max_width)
            {
                xv_error(0,
                    ERROR_STRING, XV_MSG("Menu too large for screen"),
                    ERROR_PKG, MENU,
                    0);
                return FALSE;
            }
        }
    }
 
    if (menu->item_list[0]->title)
        nrows++;
 
    menu->ncols = ncols;
    menu->nrows = nrows;
 
    return TRUE;
}

static void
compute_item_row_column(menu, item_nbr, row, column)
   Xv_menu_info		*menu;
   int			 item_nbr,
			*row,
			*column;
{
    item_nbr--;

    if (menu->column_major) { /* column major layout */

        if (item_nbr > menu->nrows-1 && menu->item_list[0]->title) {
            item_nbr = item_nbr - menu->nrows;
            *column = item_nbr / (menu->nrows-1);
            *row = item_nbr % (menu->nrows-1);
            (*column)++;
            (*row)++;
        } else {
            *column = item_nbr / menu->nrows;
            *row = item_nbr % menu->nrows;
        }

    } else { /* row major layout */

        if (menu->item_list[0]->title) {
            if (item_nbr) {
               *row = ((item_nbr-1) / menu->ncols) + 1;
               *column = (item_nbr-1) % menu->ncols;
            } else
                *row = *column = 0;  /* title item */
        } else {
            *row = item_nbr / menu->ncols;
            *column = item_nbr % menu->ncols;
        }
    }
}

