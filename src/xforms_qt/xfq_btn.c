/*
 * Motif on Qt (ours) - XForms' buttons, check marks, sliders and progress
 * bars as Qt widgets (mq_widgets.h). Qt draws them and shows hovering and
 * presses; every mouse event also goes on to the form's window, where
 * XForms finds its object, changes it and redraws it, which is when the
 * widget is told the result. Objects a Qt widget cannot stand for (symbol
 * or shaded labels, another object on top, a program's own handler) get
 * NULL here and are painted in Qt's style as before (xfq_draw).
 */
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "include/forms.h"
#include "flinternal.h"
#include "xfq.h"
#include "xfq_btn.h"

typedef struct XfqBtn {
    FL_OBJECT     * obj;
    MqButton      * b;
    struct XfqBtn * next;
} XfqBtn;

static XfqBtn *btns;
static int watching;


void
xfq_btn_forget( FL_OBJECT * obj )
{
    XfqBtn **p;

    for ( p = &btns; *p; p = &( *p )->next )
        if ( ( *p )->obj == obj )
        {
            XfqBtn *d = *p;

            *p = d->next;
            mq_button_destroy( d->b );
            free( d );
            return;
        }
}


/* the form's own window: while XForms draws into a pixmap (double
 * buffering) form->window is that pixmap */

static Window
obj_window( FL_OBJECT * obj )
{
    return obj->form && obj->form->window ? fl_get_real_object_window( obj ) : None;
}


static int
shows( XfqBtn * d )
{
    return    d->obj->visible && d->obj->form
           && d->obj->form->visible == FL_VISIBLE
           && mq_button_parent( d->b ) == obj_window( d->obj );
}


/* hidden and (de)activated objects are not redrawn, so nothing else tells us */

static void
watch( int    id    FL_UNUSED_ARG,
       void * data  FL_UNUSED_ARG )
{
    XfqBtn *d;

    watching = 0;
    if ( ! btns )
        return;
    for ( d = btns; d; d = d->next )
    {
        int f = mq_button_flags( d->b );

        if ( ! shows( d ) )
            mq_button_set_visible( d->b, 0 );
        else
            mq_button_set_flags( d->b, d->obj->active ? f & ~ MQ_BUTTON_DISABLED
                                                      : f | MQ_BUTTON_DISABLED );
    }
    watching = 1;
    fl_add_timeout( 100, watch, NULL );
}


/* a later object of the form is drawn over this one */

static int
covered( FL_OBJECT * obj )
{
    FL_OBJECT *o;

    for ( o = obj->next; o; o = o->next )
        if (    o->visible && o->objclass != FL_BEGIN_GROUP
             && o->objclass != FL_END_GROUP
             && ! (    o->objclass == FL_BUTTON
                    && ( o->type == FL_HIDDEN_BUTTON || o->type == FL_HIDDEN_RET_BUTTON ) )
             && o->x < obj->x + obj->w && obj->x < o->x + o->w
             && o->y < obj->y + obj->h && obj->y < o->y + o->h )
            return 1;
    return 0;
}


MqButton *
xfq_btn( FL_OBJECT * obj,
         int         kind )
{
    XfqBtn *d;
    Window win = obj_window( obj );

    for ( d = btns; d && d->obj != obj; d = d->next )
        /* empty */ ;
    if (    ! win || kind < 0 || obj->prehandle || obj->posthandle
         || covered( obj ) )
    {
        if ( d )
            xfq_btn_forget( obj );
        return NULL;
    }
    if ( d && ( mq_button_parent( d->b ) != win || mq_button_kind( d->b ) != kind ) )
    {
        xfq_btn_forget( obj );
        d = NULL;
    }
    if ( ! d )
    {
        MqButton *b = mq_button_new( fl_get_display( ), win, kind );

        if ( ! b )
            return NULL;
        d = calloc( 1, sizeof *d );
        d->obj = obj;
        d->b = b;
        d->next = btns;
        btns = d;
        mq_button_set_name( b, obj->label );        /* for test scripts */
        if ( ! watching )
        {
            watching = 1;
            fl_add_timeout( 100, watch, NULL );
        }
    }
    return d->b;
}


/* x, y are where XForms draws now: in the object's own pixmap when it is
 * double buffered */

void
xfq_btn_show( FL_OBJECT * obj,
              MqButton  * b,
              int         flags,
              int         x,
              int         y,
              int         w,
              int         h )
{
    if ( obj->flpixmap && obj->flpixmap->win )
    {
        x += obj->flpixmap->x - obj->x;
        y += obj->flpixmap->y - obj->y;
    }
    if ( ! obj->active )
        flags |= MQ_BUTTON_DISABLED;
    mq_button_set_flags( b, flags | ( mq_button_flags( b ) & MQ_BUTTON_MNEMONIC ) );
    mq_button_set_geometry( b, x, y, w, h );
    mq_button_set_visible( b, obj->visible );
}


int
xfq_plain_label( FL_OBJECT * obj )
{
    const char *s = obj->label;

    return    ! s || ! *s
           || (    ( *s != '@' || s[ 1 ] == '@' )
                && obj->lstyle >= FL_NORMAL_STYLE
                && obj->lstyle <= FL_BOLDITALIC_STYLE );
}


void
xfq_btn_label( FL_OBJECT * obj,
               MqButton  * b )
{
    const char *s = obj->label ? obj->label : "";
    char *t,
         *u;
    int under = -1,     /* the underlined (shortcut) letter */
        n = 0;

    if ( *s == '@' )
        s++;
    t = malloc( strlen( s ) + 1 );
    for ( ; *s; s++ )
        if ( *s == *fl_ul_magic_char )      /* follows its letter */
            under = n - 1;
        else
            t[ n++ ] = *s;
    t[ n ] = '\0';
    u = xfq_utf8( t, n, under < 0 ? n + 1 : under );    /* & doubled */
    mq_button_set_font( b, obj->lsize,
                        obj->lstyle == FL_BOLD_STYLE || obj->lstyle == FL_BOLDITALIC_STYLE,
                        obj->lstyle == FL_ITALIC_STYLE || obj->lstyle == FL_BOLDITALIC_STYLE );
    mq_button_set_flags( b, mq_button_flags( b ) | MQ_BUTTON_MNEMONIC );
    mq_button_set_text( b, u );
    mq_button_set_color( b, obj->lcol == FL_BLACK ? -1 : xfq_rgb( obj->lcol ) );
    free( u );
    free( t );
}


/* check boxes, radio and light buttons: a Qt one over the whole object,
 * with the label if it is inside */

int
xfq_mark( FL_OBJECT * obj,
          int         kind )
{
    FL_BUTTON_STRUCT *sp = obj->spec;
    int inside = fl_is_inside_lalign( obj->align ) || fl_is_center_lalign( obj->align );
    MqButton *b = xfq_btn( obj, ! inside || xfq_plain_label( obj ) ? kind : -1 );
    int pad;

    if ( ! b )
        return 0;
    if ( inside )
        xfq_btn_label( obj, b );
    else
        mq_button_set_text( b, "" );
    pad = obj->boxtype == FL_NO_BOX ? 0 : FL_abs( obj->bw ) + 2;
    if ( inside && pad < 3 )
        pad = 3;
    xfq_btn_show( obj, b,
                  ( sp->val ? MQ_BUTTON_CHECKED : 0 )
                  | ( sp->is_pushed ? MQ_BUTTON_DOWN : 0 ),
                  obj->x + pad, obj->y, obj->w - 2 * pad, obj->h );
    if ( ! inside )
        fl_draw_object_label_outside( obj );
    return 1;
}
