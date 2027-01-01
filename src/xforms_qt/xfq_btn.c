/*
 * Motif on Qt (ours) - XForms' buttons, check marks, choices, counters,
 * tabs, sliders, scroll bars and progress bars as Qt widgets (mq_widgets.h). Qt draws them and shows hovering and
 * presses; every mouse event also goes on to the form's window, where
 * XForms finds its object, changes it and redraws it, which is when the
 * widget is told the result. Objects a Qt widget cannot stand for (most
 * symbol labels, another object on top, a program's own handler) get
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
    int             part;
    MqButton      * b;
    struct XfqBtn * next;
} XfqBtn;

static XfqBtn *btns;
static int watching;


void
xfq_btn_forget( FL_OBJECT * obj )
{
    XfqBtn **p = &btns;

    while ( *p )
        if ( ( *p )->obj == obj )
        {
            XfqBtn *d = *p;

            *p = d->next;
            mq_button_destroy( d->b );
            free( d );
        }
        else
            p = &( *p )->next;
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


/* only a mark and its label: they may lie close together */

static int
bare_mark( FL_OBJECT * o )
{
    return    (    o->objclass == FL_CHECKBUTTON || o->objclass == FL_ROUNDBUTTON
                || o->objclass == FL_ROUND3DBUTTON || o->objclass == FL_LIGHTBUTTON )
           && o->boxtype == FL_NO_BOX;
}


/* a later object of the form is drawn over this one */

static int
covered( FL_OBJECT * obj )
{
    FL_OBJECT *o;

    for ( o = obj->next; o; o = o->next )
        if (    o->visible && o->parent != obj && o->objclass != FL_BEGIN_GROUP
             && o->objclass != FL_END_GROUP
             && ! ( bare_mark( o ) && bare_mark( obj ) )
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
    return xfq_btn_part( obj, 0, kind );
}


MqButton *
xfq_btn_part( FL_OBJECT * obj,
              int         part,
              int         kind )
{
    XfqBtn *d;
    Window win = obj_window( obj );

    for ( d = btns; d && ( d->obj != obj || d->part != part ); d = d->next )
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
        d->part = part;
        d->b = b;
        d->next = btns;
        btns = d;
        if ( ! part )       /* for test scripts */
            mq_button_set_name( b, obj->label );
        else
        {
            char name[ 80 ];

            snprintf( name, sizeof name, "%.70s-%d", obj->label ? obj->label : "", part );
            mq_button_set_name( b, name );
        }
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
                && obj->lstyle % FL_SHADOW_STYLE <= FL_BOLDITALIC_STYLE );
}


/* a shadowed, engraved or embossed style is the plain one in Qt's widgets */

void
xfq_btn_font( FL_OBJECT * obj  FL_UNUSED_ARG,
              MqButton  * b,
              int         style,
              int         size )
{
    style %= FL_SHADOW_STYLE;
    mq_button_set_font( b, size,
                        style == FL_BOLD_STYLE || style == FL_BOLDITALIC_STYLE,
                        style == FL_ITALIC_STYLE || style == FL_BOLDITALIC_STYLE );
}


/* "@8>": a '#' (keep the proportions) and a direction as on the number
 * pad, which turns the arrow that points to the right */

int
xfq_arrow_label( const char * s )
{
    static const char dirs[ ] = "6842";     /* right, up, left, down */
    static const int kinds[ ] = { MQ_BUTTON_ARROW_RIGHT, MQ_BUTTON_ARROW_UP,
                                  MQ_BUTTON_ARROW_LEFT, MQ_BUTTON_ARROW_DOWN };
    const char *d;
    int turn = 0,
        fast;

    if ( ! s || *s++ != '@' )
        return -1;
    if ( *s == '#' )
        s++;
    if ( *s && ( d = strchr( dirs, *s ) ) )
    {
        turn = d - dirs;
        s++;
    }
    if ( *s == '#' )
        s++;
    if ( *s != '<' && *s != '>' )
        return -1;
    if ( *s == '<' )
        turn = ( turn + 2 ) % 4;
    fast = s[ 1 ] == *s;
    if ( s[ 1 + fast ] || ( fast && turn % 2 ) )
        return -1;
    return ! fast ? kinds[ turn ] : turn ? MQ_BUTTON_FAST_LEFT : MQ_BUTTON_FAST_RIGHT;
}


int
xfq_field( FL_OBJECT  * obj,
           int          part,
           int          x,
           int          y,
           int          w,
           int          h,
           const char * text )
{
    MqButton *b = xfq_btn_part( obj, part, MQ_BUTTON_FIELD );
    char *u;

    if ( ! b )
        return 0;
    u = xfq_utf8( text, -1, -1 );
    xfq_btn_font( obj, b, obj->lstyle, obj->lsize );
    mq_button_set_text( b, u );
    mq_button_set_color( b, obj->lcol == FL_BLACK ? -1 : xfq_rgb( obj->lcol ) );
    mq_button_set_background( b, xfq_rgb( obj->col1 ) );
    xfq_btn_show( obj, b, 0, x, y, w, h );
    free( u );
    return 1;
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
    xfq_btn_font( obj, b, obj->lstyle, obj->lsize );
    mq_button_set_flags( b, mq_button_flags( b ) | MQ_BUTTON_MNEMONIC );
    mq_button_set_text( b, u );
    /* (an embossed label is often white, legible only by its shadow) */
    mq_button_set_color( b, obj->lcol == FL_BLACK || obj->lstyle >= FL_SHADOW_STYLE ?
                            -1 : xfq_rgb( obj->lcol ) );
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
    int pad,
        w;

    if ( ! b )
        return 0;
    if ( inside )
        xfq_btn_label( obj, b );
    else
        mq_button_set_text( b, "" );
    pad = obj->boxtype == FL_NO_BOX ? 0 : FL_abs( obj->bw ) + 2;
    if ( inside && pad < 3 )
        pad = 3;
    w = obj->w - 2 * pad;
    if ( inside && obj->boxtype == FL_NO_BOX )      /* XForms lets a label run over */
        w = FL_max( w, mq_button_text_width( b ) );
    xfq_btn_show( obj, b,
                  ( sp->val ? MQ_BUTTON_CHECKED : 0 )
                  | ( sp->is_pushed ? MQ_BUTTON_DOWN : 0 ),
                  obj->x + pad, obj->y, w, obj->h );
    if ( ! inside )
        fl_draw_object_label_outside( obj );
    return 1;
}
