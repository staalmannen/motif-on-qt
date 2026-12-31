#ifndef lint
#ifdef sccs
static char     sccsid[] = "@(#)notice_pt.c 1.26 93/06/28";
#endif
#endif

/*
 *	(c) Copyright 1989 Sun Microsystems, Inc. Sun design patents 
 *	pending in the U.S. and foreign countries. See LEGAL_NOTICE 
 *	file for terms of the license.
 */

#include <stdio.h>
#include <xview_private/noticeimpl.h>
#include <olgx/olgx.h>
#include <xview_private/portable.h>
#include <xview_private/draw_impl.h>
#include <xview_private/pw_impl.h>
#include <xview/server.h>
#include <xview/cms.h>
#include <mq_dialogs.h>
#include <stdlib.h>
#include <string.h>

/*
 * motif-on-qt: notices that wait for an answer are Qt message boxes: the
 * notice's lines as the text, its buttons left to right, the default (yes)
 * button on Return. Closing or escaping the box is ACTION_DISMISS, which in
 * XView presses the default button. Returns the button's value, and sets
 * the notice's result and NOTICE_STATUS as XView's own notice does.
 */
/* the notice's lines as one text, its button labels ('&' doubled: a Qt
 * mnemonic mark, shown as it is in XView) and the default one */
static void
xvq_notice_texts(notice, textp, labelsp, np, defp)
Notice_info	*notice;
char		**textp;
const char	***labelsp;
int		*np, *defp;
{
    struct notice_msgs		*m;
    struct notice_buttons	*b;
    const char			**labels;
    int				n = 0, def = 0, len = 1;
    char			*text;

    for (m = notice->msg_info; m; m = m->next)
	len += (m->string ? strlen((char *)m->string) : 0) + 1;
    text = (char *)calloc(1, len);
    for (m = notice->msg_info; m; m = m->next) {
	if (m != notice->msg_info) strcat(text, "\n");
	if (m->string) strcat(text, (char *)m->string);
    }
    for (b = notice->button_info; b; b = b->next) n++;
    labels = (const char **)calloc(n ? n : 1, sizeof(char *));
    n = 0;
    for (b = notice->button_info; b; b = b->next) {
	const char *l = b->string ? (char *)b->string : "";
	char *q = (char *)malloc(2 * strlen(l) + 1), *o = q;
	for (; *l; l++) { if (*l == '&') *o++ = '&'; *o++ = *l; }
	*o = 0;
	if (b->is_yes) def = n;
	labels[n++] = q;
    }
    *textp = text; *labelsp = labels; *np = n; *defp = def;
}

static void
xvq_notice_texts_free(text, labels, n)
char		*text;
const char	**labels;
int		n;
{
    while (n-- > 0) free((char *)labels[n]);
    free(labels);
    free(text);
}

Pkg_private int
xvq_notice_qt(notice)
Notice_info	*notice;
{
    Xv_Window			owner = notice->owner_window ? notice->owner_window : notice->client_window;
    Display			*dpy = owner ? (Display *)xv_get(owner, XV_DISPLAY) : (Display *)NULL;
    Window			win = owner ? (Window)xv_get(owner, XV_XID) : None;
    struct notice_buttons	*b;
    const char			**labels;
    int				n, def, pressed, value;
    char			*text;

    xvq_notice_texts(notice, &text, &labels, &n, &def);
    pressed = mq_message_box(dpy, win, MQ_MESSAGE_PLAIN, "", text, labels, n, def);
    xvq_notice_texts_free(text, labels, n);
    if (pressed < 0) pressed = def;
    value = NOTICE_FAILED;
    for (b = notice->button_info, n = 0; b; b = b->next, n++)
	if (n == pressed) value = b->value;
    notice->result = value;
    if (notice->result_ptr) *(notice->result_ptr) = value;
    return value;
}

/*
 * XView Public
 */
Xv_public char xv_iso_default_action;
Xv_public char xv_iso_next_element;
Xv_public char xv_iso_select;

/*
 * Table containing valid values for OpenWindows.KeyboardCommands resource
 */
#ifndef __linux__
Xv_private_data Defaults_pairs xv_kbd_cmds_value_pairs[4];
#else
/* Global already defined and initialized in server/server.c */
extern Defaults_pairs xv_kbd_cmds_value_pairs[4];
#endif

/*
 * --------------------------- Cursor Stuff -------------------------
 */


extern void     xv_help_save_image();

#ifdef OW_I18N
extern struct pr_size xv_pf_textwidth_wc();
#else
extern struct pr_size xv_pf_textwidth();
#endif
Xv_private Time	xv_sel_get_last_event_time();

/*
 * --------------------------- DISPLAY PROCS ------------------------
 */

Pkg_private void     notice_build_button();
Pkg_private int      notice_text_width();
Pkg_private int      notice_button_width();
static void     notice_paint_button();
static void     notice_get_button_pin_points();
static notice_buttons_handle notice_button_for_event();
static void     notice_copy_event();
static Xv_window	notice_get_focus_win();
static int	notice_show_focus_win();
#ifdef __STDC__
static int	notice_quadrant(Rect notice_screen_rect, int x, int y);
#else
static int	notice_quadrant();
#endif

/*
 * --------------------------- STATICS ------------------------------
 */

extern Defaults_pairs bell_types[];

#define NOTICE_INVERT_BUTTON	1
#define NOTICE_NORMAL_BUTTON	0
static notice_buttons_handle	notice_get_prev_button();

static int notice_quadrant(Rect	notice_screen_rect, int x, int y);

/*
 * --------------------------- Externals ----------------------------
 */

Xv_private Graphics_info *xv_init_olgx();


/*
 * ----------------------- Public Interface -------------------------
 */

/*VARARGS*/
Xv_public int
#ifdef ANSI_FUNC_PROTO
notice_prompt(Xv_Window client_window, Event *event, ...)
#else
notice_prompt(client_window, event, va_alist)
    Xv_Window       client_window;
    Event          *event;
va_dcl
#endif
{
    va_list			valist;
    int				result;
    notice_handle	 	notice;
    AVLIST_DECL;

    if (!client_window) {
	xv_error((Xv_object)NULL,
		 ERROR_STRING,
	     XV_MSG("NULL parent window passed to notice_prompt(). Not allowed."),
	         ERROR_PKG, NOTICE,
		 NULL);
	return (NOTICE_FAILED);
    }
#ifndef DISABLE_NOTICES
    notice = (struct notice *) xv_calloc(1, sizeof(struct notice));

    if (!notice) {
        xv_error((Xv_object)NULL,
            ERROR_STRING, 
	    XV_MSG("Malloc failed."),
	    ERROR_PKG, NOTICE,
            NULL);

        return (NOTICE_FAILED);
    }


    /*
     * Get notice default settings
     */
    notice_use_audible_bell = defaults_get_enum("openWindows.beep",
                                "OpenWindows.Beep", bell_types);
    /*
     * Make notice pkg look for new resource OpenWindows.PopupJumpCursor
     * first before Notice.JumpCursor
     */
    if (defaults_exists("openWindows.popupJumpCursor", "OpenWindows.PopupJumpCursor"))  {
        notice_jump_cursor = (int)defaults_get_boolean("openWindows.popupJumpCursor", 
			"OpenWindows.PopupJumpCursor", (Bool) TRUE);
    }
    else  {
        notice_jump_cursor = (int)defaults_get_boolean("notice.jumpCursor", 
			"Notice.JumpCursor", (Bool) TRUE);
    }
    default_beeps = defaults_get_integer("notice.beepCount", 
			"Notice.BeepCount", 1);

    (void) notice_defaults(notice);

    notice->event = (Event *) event;
    notice->client_window = client_window;
    notice->owner_window = notice->fullscreen_window = (Xv_Window)NULL;

    VA_START(valist, event);
    MAKE_AVLIST(valist, avlist);
    va_end(valist);

    /*
     * Should consume attributes that should only be used
     * for NOTICE object here
     */

    (void) notice_generic_set(notice, avlist, FALSE);

    if (!notice->notice_font)  {
	notice_determine_font(client_window, notice);
    }

    result = notice_block_popup(notice);

    /*
     * Clean up
     */
    notice_free_button_structs(notice->button_info);
    notice_free_msg_structs(notice->msg_info);
    if (notice->fullscreen_window)  {
	xv_destroy(notice->fullscreen_window);
    }
    free((char *)notice);

    return (result);
#else
    return (NOTICE_YES);
#endif
}

/*
 * ----------------------PRIVATE PROCS-------------------------------
 */

Pkg_private int
notice_block_popup(notice)
Notice_info	*notice;
{
    /* motif-on-qt: a Qt message box (above) */
    /* motif-on-qt: a Qt message box (above) */
    return xvq_notice_qt(notice);
}

/*
 * motif-on-qt: notices that do not block (NOTICE_BLOCK_THREAD FALSE) are
 * Qt message boxes that do not wait. An itimer polls the box; a button, or
 * closing it (ACTION_DISMISS, the default button in XView), sets the
 * notice's result and NOTICE_STATUS, calls its event proc and takes the
 * notice down, as XView's notice panel buttons do.
 */
Pkg_private int xvq_notice_open_find();

typedef struct xvq_open {
    Notice_info		*notice;
    MqMessageBoxOpen	*box;
    struct xvq_open	*next;
} Xvq_open;
static Xvq_open	*xvq_open_list;
static int	xvq_open_timer_set;

static Notify_value
xvq_open_timer(client, which)
Notify_client	client;
int		which;
{
    Xvq_open	*o;

    xvq_open_timer_set = 0;
    for (o = xvq_open_list; o; o = o->next) {
	int pressed = mq_message_box_result(o->box);
	if (pressed != -2) {
	    Notice_info			*notice = o->notice;
	    struct notice_buttons	*b;
	    int				n, value = NOTICE_FAILED, def = NOTICE_FAILED;
	    Event			ev;

	    for (b = notice->button_info, n = 0; b; b = b->next, n++) {
		if (n == pressed) value = b->value;
		if (b->is_yes) def = b->value;
	    }
	    if (pressed < 0) value = def;
	    notice->result = value;
	    if (notice->result_ptr) *(notice->result_ptr) = value;
	    if (notice->event_proc) {
		memset(&ev, 0, sizeof ev);
		(notice->event_proc)(NOTICE_PUBLIC(notice), value, &ev);
	    }
	    /* the list may have changed: take the notice down, start over */
	    if (xvq_notice_open_find(notice))
		xv_set(NOTICE_PUBLIC(notice), XV_SHOW, FALSE, NULL);
	    return xvq_open_timer(client, which);
	}
    }
    if (xvq_open_list) {
	struct itimerval t;
	t.it_value.tv_sec = 0; t.it_value.tv_usec = 50000;
	t.it_interval.tv_sec = 0; t.it_interval.tv_usec = 0;
	notify_set_itimer_func((Notify_client)&xvq_open_list, xvq_open_timer, ITIMER_REAL, &t, NULL);
	xvq_open_timer_set = 1;
    }
    return NOTIFY_DONE;
}

int
xvq_notice_open_find(notice)
Notice_info	*notice;
{
    Xvq_open	*o;
    for (o = xvq_open_list; o; o = o->next)
	if (o->notice == notice) return 1;
    return 0;
}

Pkg_private void
xvq_notice_open(notice)
Notice_info	*notice;
{
    Xv_Window			owner = notice->owner_window ? notice->owner_window : notice->client_window;
    Display			*dpy = owner ? (Display *)xv_get(owner, XV_DISPLAY) : (Display *)NULL;
    Window			win = owner ? (Window)xv_get(owner, XV_XID) : None;
    char			*text;
    const char			**labels;
    int				n, def;
    Xvq_open			*o;

    if (xvq_notice_open_find(notice)) return;
    xvq_notice_texts(notice, &text, &labels, &n, &def);
    o = (Xvq_open *)calloc(1, sizeof *o);
    o->notice = notice;
    o->box = mq_message_box_open(dpy, win, MQ_MESSAGE_PLAIN, "", text, labels, n, def);
    o->next = xvq_open_list;
    xvq_open_list = o;
    xvq_notice_texts_free(text, labels, n);
    if (!xvq_open_timer_set)
	xvq_open_timer((Notify_client)&xvq_open_list, ITIMER_REAL);
}

Pkg_private void
xvq_notice_close(notice)
Notice_info	*notice;
{
    Xvq_open	**p, *o;
    for (p = &xvq_open_list; (o = *p); p = &o->next)
	if (o->notice == notice) {
	    *p = o->next;
	    mq_message_box_close(o->box);
	    free(o);
	    return;
	}
}
