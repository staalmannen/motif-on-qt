/*
 * motif-on-qt (ours): a text subwindow (textedit's window, a TEXTSW in any
 * program) as a Qt plain text edit (mq_widgets.h) laid over its view. The
 * textsw keeps its entity stream, insertion point and selection, which the
 * program and XView's own commands read and change: what is typed goes in
 * by textsw_replace (read-only textsws refuse it in Qt), Qt's cursor and
 * selection become the textsw's, and changes made elsewhere (loading a
 * file, Find and Replace, the program) show in Qt: a ticker compares
 * TEXTSW_EDIT_COUNT, the length and the insertion point. Keys Qt has no use
 * for (Meta and function keys) go on to the view window, so XView's own
 * bindings still run. Qt's scroll bar replaces the textsw's. Textsws with
 * more than one view (split) and command and terminal windows (TERMSW)
 * stay XView's.
 * The textsw's text is Latin-1 here (no OW_I18N); Qt's is UTF-8.
 */
#include <xview_private/primal.h>
#include <xview_private/txt_impl.h>
#include <xview_private/ev_impl.h>
#include <xview/textsw.h>
#include <xview/openwin.h>
#include <X11/Xlib.h>
#include <mq_widgets.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

extern Xv_pkg xv_textsw_pkg;

typedef struct Xvq_textsw {
    Textsw_view_handle view;
    MqLineEdit	   *e;
    char	   *shown;		/* the textsw's text as Qt has it (UTF-8) */
    int		    edits;		/* TEXTSW_EDIT_COUNT when synced */
    long	    length;
    Es_index	    cursor, anchor;	/* the textsw's, as last given to Qt */
    int		    pending;		/* Qt has something to say */
    int		    had_focus;		/* XView's focus, when last looked */
    struct Xvq_textsw *next;
} Xvq_textsw;

static Xvq_textsw *xvq_textsws;
static int	   xvq_ticking;

static Xvq_textsw *
xvq_find(view)
    Textsw_view_handle view;
{
    Xvq_textsw *d;
    for (d = xvq_textsws; d; d = d->next)
	if (d->view == view)
	    return d;
    return NULL;
}

Pkg_private void
xvq_textsw_forget(view)
    Textsw_view_handle view;
{
    Xvq_textsw **p, *d;
    for (p = &xvq_textsws; *p; p = &(*p)->next)
	if ((*p)->view == view) {
	    d = *p;
	    *p = d->next;
	    mq_line_edit_destroy(d->e);
	    free(d->shown);
	    free(d);
	    return;
	}
}

/* Latin-1 <-> UTF-8, and positions between them */
static char *
xvq_utf8(s, n)
    const unsigned char *s;
    long n;
{
    char *r = malloc(2 * n + 1), *o = r;
    long i;
    for (i = 0; i < n; i++) {
	if (s[i] < 0x80)
	    *o++ = s[i];
	else {
	    *o++ = 0xc0 | (s[i] >> 6);
	    *o++ = 0x80 | (s[i] & 0x3f);
	}
    }
    *o = 0;
    return r;
}

static char *
xvq_latin1(s, n, out_len)
    const unsigned char *s;
    long n, *out_len;
{
    char *r = malloc(n + 1), *o = r;
    long i = 0;
    while (i < n) {
	unsigned c = s[i];
	if (c < 0x80) { *o++ = c; i++; }
	else if ((c & 0xe0) == 0xc0 && i + 1 < n) { unsigned v = ((c & 0x1f) << 6) | (s[i + 1] & 0x3f); *o++ = v < 0x100 ? v : '?'; i += 2; }
	else { int k = (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 1; *o++ = '?'; i += k; }
    }
    *o = 0;
    *out_len = o - r;
    return r;
}

static long			/* characters in the first n bytes */
xvq_chars(s, n)
    const char *s;
    long n;
{
    long i, c = 0;
    for (i = 0; i < n && s[i]; i++)
	if ((s[i] & 0xc0) != 0x80)
	    c++;
    return c;
}

static long			/* bytes of the first n characters */
xvq_bytes(s, n)
    const char *s;
    long n;
{
    long i = 0;
    while (n > 0 && s[i]) {
	i++;
	while ((s[i] & 0xc0) == 0x80)
	    i++;
	n--;
    }
    return i;
}

static int
xvq_wanted(folio)
    Textsw_folio folio;
{
    Textsw public = TEXTSW_PUBLIC(folio);
    if ((Xv_pkg *) xv_get(public, XV_TYPE) != &xv_textsw_pkg)
	return 0;			/* a TERMSW (cmdtool, shelltool) */
    return folio->first_view && !folio->first_view->next;
}

static void xvq_push();
static void xvq_pull();

/* polls the textsws, and runs what Qt reported */
static Notify_value
xvq_tick(client, which)
    Notify_client client;
    int which;
{
    Xvq_textsw *d, *next;
    for (d = xvq_textsws; d; d = next) {
	next = d->next;
	if (d->pending) {
	    d->pending = 0;
	    xvq_pull(d);
	    if (!xvq_find(d->view))
		continue;
	}
	{
	    Xv_Window vw = VIEW_REP_TO_ABS(d->view);
	    Textsw_folio folio = FOLIO_FOR_VIEW(d->view);
	    mq_line_edit_set_geometry(d->e, 0, 0, (int) xv_get(vw, XV_WIDTH), (int) xv_get(vw, XV_HEIGHT));
	    /* XView gave the view the keyboard focus (KBD_USE): the editor
	     * takes it (when it is given: XView may not take it back) */
	    int has = (folio->state & TXTSW_HAS_FOCUS) && folio->focus_view == vw;
	    if (has && !d->had_focus && !mq_line_edit_has_focus(d->e))
		mq_line_edit_focus(d->e);
	    d->had_focus = has;
	}
	xvq_push(d, 0);
    }
    if (!xvq_textsws) {
	notify_set_itimer_func((Notify_client) &xvq_textsws, NOTIFY_FUNC_NULL, ITIMER_REAL, NULL, NULL);
	xvq_ticking = 0;
    }
    return NOTIFY_DONE;
}

static void
xvq_start()
{
    struct itimerval timer;
    if (xvq_ticking)
	return;
    xvq_ticking = 1;
    timer.it_value.tv_sec = 0;
    timer.it_value.tv_usec = 100000;
    timer.it_interval = timer.it_value;
    notify_set_itimer_func((Notify_client) &xvq_textsws, (Notify_func) xvq_tick, ITIMER_REAL, &timer, NULL);
}

static void
xvq_notify(e, what, data)
    MqLineEdit *e;
    int what;
    void *data;
{
    Xvq_textsw *d = (Xvq_textsw *) data;
    if (what == MQ_EDIT_CHANGED || what == MQ_EDIT_CURSOR)
	d->pending = 1;
}

/* the textsw's text, insertion point and selection to Qt (force: always
 * read the text) */
static void
xvq_push(d, force)
    Xvq_textsw *d;
    int force;
{
    Textsw_folio folio = FOLIO_FOR_VIEW(d->view);
    Textsw public = TEXTSW_PUBLIC(folio);
    int edits = (int) xv_get(public, TEXTSW_EDIT_COUNT);
    long length = (long) xv_get(public, TEXTSW_LENGTH);
    Es_index ins = (Es_index) xv_get(public, TEXTSW_INSERTION_POINT);
    Es_index first = 0, last = 0, cursor, anchor;

    if (force || edits != d->edits || length != d->length || !d->shown) {
	char *buf = malloc(length + 1), *u;
	xv_get(public, TEXTSW_CONTENTS, 0, buf, length);
	u = xvq_utf8((unsigned char *) buf, length);
	free(buf);
	d->edits = edits;
	d->length = length;
	if (!d->shown || strcmp(u, d->shown)) {
	    free(d->shown);
	    d->shown = u;
	    mq_line_edit_set_text(d->e, u);
	    d->cursor = d->anchor = -2;
	} else
	    free(u);
    }
    ev_get_selection(folio->views, &first, &last, EV_SEL_PRIMARY);
    cursor = anchor = ins;
    if (first < last && first <= length) {
	if (ins == first) { cursor = first; anchor = last; }
	else { cursor = last; anchor = first; }
    }
    if (cursor != d->cursor || anchor != d->anchor) {
	d->cursor = cursor;
	d->anchor = anchor;
	mq_line_edit_set_selection(d->e, (int) xvq_bytes(d->shown, cursor), (int) xvq_bytes(d->shown, anchor));
    }
}

/* what the user did in Qt, into the textsw */
static void
xvq_pull(d)
    Xvq_textsw *d;
{
    Textsw_folio folio = FOLIO_FOR_VIEW(d->view);
    Textsw public = TEXTSW_PUBLIC(folio);
    Textsw_view view_public = VIEW_REP_TO_ABS(d->view);
    char *now = mq_line_edit_text(d->e);
    int c, a;
    if (!now)
	return;
    if (d->shown && strcmp(now, d->shown)) {
	const char *was = d->shown;
	long n = strlen(was), m = strlen(now), p = 0, e = 0, len;
	char *ins;
	while (p < n && p < m && was[p] == now[p]) p++;
	while (p > 0 && (now[p] & 0xc0) == 0x80) p--;	/* a whole character */
	while (e < n - p && e < m - p && was[n - 1 - e] == now[m - 1 - e]) e++;
	while (e > 0 && (now[m - e] & 0xc0) == 0x80) e--;
	ins = xvq_latin1((unsigned char *) now + p, m - p - e, &len);
	textsw_replace(view_public, (Es_index) xvq_chars(was, p), (Es_index) xvq_chars(was, n - e), ins, len);
	free(ins);
	{
	    /* the textsw's text now: Qt's (left alone, cursor and all), or
	     * not (refused: it goes back to Qt) */
	    long length = (long) xv_get(public, TEXTSW_LENGTH);
	    char *buf = malloc(length + 1), *u;
	    xv_get(public, TEXTSW_CONTENTS, 0, buf, length);
	    u = xvq_utf8((unsigned char *) buf, length);
	    free(buf);
	    if (!strcmp(u, now)) {
		free(d->shown);
		d->shown = u;
		d->edits = (int) xv_get(public, TEXTSW_EDIT_COUNT);
		d->length = length;
	    } else {
		free(u);
		xvq_push(d, 1);
	    }
	}
    }
    if (d->shown && !strcmp(now, d->shown)) {
	long cc, ac;
	mq_line_edit_selection(d->e, &c, &a);
	cc = xvq_chars(d->shown, c);
	ac = xvq_chars(d->shown, a);
	if (cc != (long) xv_get(public, TEXTSW_INSERTION_POINT))
	    xv_set(public, TEXTSW_INSERTION_POINT, (Es_index) cc, NULL);
	if (ac != cc)
	    textsw_set_selection(public, (Es_index) (ac < cc ? ac : cc), (Es_index) (ac < cc ? cc : ac), EV_SEL_PRIMARY);
	else if (d->anchor != d->cursor)
	    textsw_set_selection(public, ES_INFINITY, ES_INFINITY, EV_SEL_PRIMARY);
	d->cursor = cc;
	d->anchor = ac;
    }
    free(now);
}

/* the view was painted or resized: its Qt editor there and current */
Pkg_private void
xvq_textsw_sync(view)
    Textsw_view_handle view;
{
    Textsw_folio folio = FOLIO_FOR_VIEW(view);
    Textsw public = TEXTSW_PUBLIC(folio);
    Xv_Window vw = VIEW_REP_TO_ABS(view);
    Window win = (Window) xv_get(vw, XV_XID);
    Xvq_textsw *d = xvq_find(view);
    int flags;

    if (!win || !xvq_wanted(folio)) {
	if (d)
	    xvq_textsw_forget(view);
	return;
    }
    if (d && mq_line_edit_parent(d->e) != win) {
	xvq_textsw_forget(view);
	d = NULL;
    }
    if (!d) {
	MqLineEdit *e = mq_text_edit_new((Display *) XV_DISPLAY_FROM_WINDOW(vw), win);
	if (!e)
	    return;
	d = (Xvq_textsw *) calloc(1, sizeof *d);
	d->view = view;
	d->e = e;
	d->cursor = d->anchor = -2;
	d->next = xvq_textsws;
	xvq_textsws = d;
	mq_line_edit_set_notify(e, xvq_notify, d);
	xvq_start();
    }
    /* Qt's scroll bar instead of the textsw's (made after the first paint):
     * the view takes its place */
    view->state |= TXTSW_SCROLLBAR_DISABLED;
    view->scrollbar = XV_NULL;
    if (xv_get(public, OPENWIN_VERTICAL_SCROLLBAR, vw))
	xv_set(public, WIN_VERTICAL_SCROLLBAR, NULL, NULL);
    flags = MQ_EDIT_REPORT_CURSOR | MQ_EDIT_TABS | MQ_EDIT_MONOSPACE | MQ_EDIT_TOOLKIT_MENU;
    if (TXTSW_IS_READ_ONLY(folio))
	flags |= MQ_EDIT_READONLY;
    if ((int) xv_get(public, TEXTSW_LINE_BREAK_ACTION) != TEXTSW_CLIP)
	flags |= MQ_EDIT_WRAP;
    mq_line_edit_set_flags(d->e, flags);
    mq_line_edit_set_geometry(d->e, 0, 0, (int) xv_get(vw, XV_WIDTH), (int) xv_get(vw, XV_HEIGHT));
    xvq_push(d, 0);
    mq_line_edit_set_visible(d->e, 1);
}
