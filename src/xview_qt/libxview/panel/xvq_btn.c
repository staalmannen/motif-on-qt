/*
 * motif-on-qt (ours): panel buttons and choices as Qt widgets. Qt draws
 * them and shows them pressed; every mouse event also goes on to the
 * panel's paint window (mq_widgets.h), so XView's own code previews,
 * accepts, opens menus and calls the notify procs, and tells us the
 * result by painting. Only a combo box (a choice stack) works by itself:
 * the entry picked comes back through a notifier timer, never from inside
 * Qt's event processing.
 */
#include <stdlib.h>
#include <string.h>
#include <xview_private/panel_impl.h>
#include <xview/cms.h>
#include <xview/font.h>
#include <xview/server.h>
#include <xview/svrimage.h>
#include <xview_private/draw_impl.h>
#include "xvq_btn.h"

typedef struct Xvq_btn {
    Item_info	   *ip;
    int		    idx;
    MqButton	   *b;
    int		    focus;
    int		    picked;		/* combo box: entry, -1 none */
    void	  (*proc)();
    struct Xvq_btn *next;
} Xvq_btn;

static Xvq_btn *xvq_btns;
static int xvq_timer_set;

static Xvq_btn *
find (MqButton *b)
{
    Xvq_btn *d;

    for (d = xvq_btns; d; d = d->next)
	if (d->b == b)
	    return d;
    return NULL;
}

int
xvq_in_view (Panel_info *panel, Window win)
{
    Xv_Window pw;

    if (!win)
	return FALSE;
    PANEL_EACH_PAINT_WINDOW (panel, pw)
	if (pw && (Window) xv_get (pw, XV_XID) == win)
	    return TRUE;
    PANEL_END_EACH_PAINT_WINDOW
    return FALSE;
}

Window
xvq_focus_window (Panel_info *panel)
{
    Xv_Window pw;

    /* focus_pw may be of a view taken away: only look at it if it is not */
    PANEL_EACH_PAINT_WINDOW (panel, pw)
	if (pw && pw == panel->focus_pw)
	    return (Window) xv_get (pw, XV_XID);
    PANEL_END_EACH_PAINT_WINDOW
    return None;
}

static Notify_value
timer (Notify_client client, int which)
{
    Xvq_btn *d;

    xvq_timer_set = 0;
    for (d = xvq_btns; d; d = d->next)
	if (d->picked >= 0) {
	    int n = d->picked;

	    d->picked = -1;
	    if (d->proc)
		(*d->proc) (d->ip, n);	/* may change the list */
	    break;
	}
    return NOTIFY_DONE;
}

static void
notify (MqButton *b, int entry, void *data)
{
    struct itimerval t;

    ((Xvq_btn *) data)->picked = entry;
    if (xvq_timer_set)
	return;
    memset (&t, 0, sizeof t);
    t.it_value.tv_usec = 1000;
    xvq_timer_set = 1;
    notify_set_itimer_func ((Notify_client) &xvq_btns, (Notify_func) timer, ITIMER_REAL, &t, NULL);
}

void
xvq_btn_forget (Item_info *ip, int from)
{
    Xvq_btn **p = &xvq_btns, *d;

    while ((d = *p))
	if (d->ip == ip && d->idx >= from) {
	    *p = d->next;
	    mq_button_destroy (d->b);
	    free (d);
	} else
	    p = &d->next;
}

MqButton *
xvq_btn (Item_info *ip, int idx, int kind, Xv_Window pw)
{
    Window win = pw ? (Window) xv_get (pw, XV_XID) : None;
    Xvq_btn **p = &xvq_btns, *d;
    MqButton *b;
    int focus = FALSE;

    if (!win)
	return NULL;
    while ((d = *p)) {
	Window parent = mq_button_parent (d->b);

	if (d->ip == ip && d->idx == idx) {
	    focus = d->focus;
	    if (parent == win && mq_button_kind (d->b) == kind)
		return d->b;
	    if (parent == win || !xvq_in_view (ip->panel, parent))
		parent = None;	/* another kind now, or an old view's */
	}
	if (parent == None) {	/* or its view has been taken away */
	    *p = d->next;
	    mq_button_destroy (d->b);
	    free (d);
	} else
	    p = &d->next;
    }
    b = mq_button_new ((Display *) XV_DISPLAY_FROM_WINDOW (pw), win, kind);
    if (!b)
	return NULL;
    d = (Xvq_btn *) calloc (1, sizeof *d);
    d->ip = ip;
    d->idx = idx;
    d->b = b;
    d->focus = focus;
    d->picked = -1;
    d->next = xvq_btns;
    xvq_btns = d;
    return b;
}

void
xvq_btn_picked (MqButton *b, void (*proc) ())
{
    Xvq_btn *d = find (b);

    if (d) {
	d->proc = proc;
	mq_button_set_notify (b, notify, d);
    }
}

void
xvq_btn_show (Item_info *ip, MqButton *b, Rect *rect, Panel_image *label, int color_index, int flags)
{
    Xvq_btn *d = find (b);

    if (label && label->im_type == PIT_SVRIM) {
	Pixrect *im = (Pixrect *) image_svrim (label);
	int w = 0, h = 0;
	unsigned *argb = im ? xvq_read_image (im, NULL, &w, &h) : NULL;

	mq_button_set_text (b, "");
	mq_button_set_image (b, argb, w, h, im && (int) xv_get ((Xv_opaque) im, SERVER_IMAGE_DEPTH) == 1);
	free (argb);
    } else if (label) {
	char *s = xvq_utf8 ((unsigned char *) (image_string (label) ? image_string (label) : ""));

	mq_button_set_image (b, NULL, 0, 0, 0);
	mq_button_set_text (b, s);
	free (s);
    }
    if (color_index >= 0) {
	Xv_Drawable_info *info;

	DRAWABLE_INFO_MACRO (ip->panel->paint_window->pw, info);
	mq_button_set_color (b, (long) ((unsigned long) xv_get (xv_cms (info), CMS_PIXEL, color_index) & 0xffffff));
    } else
	mq_button_set_color (b, -1);
    if (inactive (ip))
	flags |= MQ_BUTTON_DISABLED;
    if (d && d->focus)
	flags |= MQ_BUTTON_FOCUS;
    mq_button_set_flags (b, flags);
    mq_button_set_geometry (b, rect->r_left, rect->r_top, rect->r_width, rect->r_height);
    mq_button_set_visible (b, !hidden (ip));
}

void
xvq_btn_hide (Item_info *ip)
{
    Xvq_btn *d;

    for (d = xvq_btns; d; d = d->next)
	if (d->ip == ip)
	    mq_button_set_visible (d->b, FALSE);
}

int
xvq_btn_focus (Item_info *ip, int idx)
{
    Xvq_btn *d;
    int any = FALSE;

    for (d = xvq_btns; d; d = d->next)
	if (d->ip == ip) {
	    int f = mq_button_flags (d->b) & ~MQ_BUTTON_FOCUS;

	    any = TRUE;
	    d->focus = d->idx == idx && ip->panel->status.mouseless;
	    mq_button_set_flags (d->b, d->focus ? f | MQ_BUTTON_FOCUS : f);
	}
    if (any) {
	Frame frame = xv_get (PANEL_PUBLIC (ip->panel), WIN_FRAME);
	Xv_Window focus_win = xv_get (frame, FRAME_FOCUS_WIN);

	if (focus_win)
	    xv_set (focus_win, XV_SHOW, FALSE, NULL);
    }
    return any;
}
