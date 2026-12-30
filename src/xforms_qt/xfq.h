/*
 * Motif on Qt - helpers for the XForms replacement sources in this
 * directory (Qt's menus, tooltips, dialogs and style for XForms)
 */
#ifndef XFQ_H
#define XFQ_H

#include <stdlib.h>
#include <string.h>

#include "mq_menus.h"
#include "mq_tooltips.h"
#include "mq_dialogs.h"
#include "mq_style.h"

/* XForms text is in the locale's 8-bit encoding (Latin-1 in its demos);
 * Qt's pieces take UTF-8. Text that is valid UTF-8 already is kept.
 * Returns a malloc'ed copy of n bytes of s (n < 0: all of it); with
 * mnemonic >= 0 an '&' is put before that byte and other '&' doubled. */
static inline int
xfq_valid_utf8( const unsigned char * s,
                int                   n )
{
    int i = 0, j, k;

    while ( i < n )
    {
        if ( s[ i ] < 0x80 )
        {
            i++;
            continue;
        }
        k = ( s[ i ] & 0xe0 ) == 0xc0 ? 1 : ( s[ i ] & 0xf0 ) == 0xe0 ? 2
            : ( s[ i ] & 0xf8 ) == 0xf0 ? 3 : -1;
        if ( k < 0 || i + k >= n )
            return 0;
        for ( j = 1; j <= k; j++ )
            if ( ( s[ i + j ] & 0xc0 ) != 0x80 )
                return 0;
        i += k + 1;
    }
    return 1;
}

static inline char *
xfq_utf8( const char * s,
          int          n,
          int          mnemonic )
{
    const unsigned char *u = ( const unsigned char * ) ( s ? s : "" );
    int utf8, i;
    char *r, *o;

    if ( n < 0 )
        n = strlen( ( const char * ) u );
    utf8 = xfq_valid_utf8( u, n );
    o = r = malloc( 3 * n + 2 );
    for ( i = 0; i < n; i++ )
    {
        if ( mnemonic >= 0 )
        {
            if ( i == mnemonic )
                *o++ = '&';
            else if ( u[ i ] == '&' )
                *o++ = '&';
        }
        if ( u[ i ] < 0x80 || utf8 )
            *o++ = u[ i ];
        else
        {
            *o++ = 0xc0 | ( u[ i ] >> 6 );
            *o++ = 0x80 | ( u[ i ] & 0x3f );
        }
    }
    *o = '\0';
    return r;
}

#endif

/* For files that include forms.h first: an XForms resource string, or def
 * when the program set none */
#ifdef FL_VERSION
static inline const char *
xfq_resource( const char * name,
              const char * def,
              char       * buf )
{
    buf[ 0 ] = '\0';
    fl_get_resource( name, NULL, FL_STRING, NULL, buf, 256 );
    return buf[ 0 ] ? buf : def;
}

/* A Qt message box for the goodies: XForms text converted, buttons in
 * order; returns the index pressed or -1 */
static inline int
xfq_message( int          kind,
             const char * title,
             const char * text,
             const char * const * buttons,
             int          n,
             int          def )
{
    char *t = xfq_utf8( title, -1, -1 ),
         *s = xfq_utf8( text, -1, -1 ),
         *b[ 3 ];
    int i, r;

    for ( i = 0; i < n && i < 3; i++ )
        b[ i ] = xfq_utf8( buttons[ i ], -1, -1 );
    r = mq_message_box( flx->display, None, kind, t, s,
                        ( const char * const * ) b, i, def );
    while ( --i >= 0 )
        free( b[ i ] );
    free( t );
    free( s );
    return r;
}
#endif

/* Qt's style for XForms' objects, drawn into the window or pixmap XForms
 * draws to now (flx->win, flx->gc: files that include flinternal.h) */
#ifdef FL_VERSION
/* the colour index of Qt's base (text field) colour, the last there is */
#define XFQ_BASE_COL ( FL_MAX_COLS - 1 )

static inline int
xfq_look( void )
{
    return mq_use_qt_style( );
}

/* -1 for XForms' default colours (the style's own then), else the colour */
static inline long
xfq_rgb( FL_COLOR c )
{
    int r, g, b;

    if ( c == FL_COL1 || c == FL_MCOL || c == FL_NoColor )
        return -1;
    fl_getmcolor( c, &r, &g, &b );
    return ( ( long ) r << 16 ) | ( g << 8 ) | b;
}

static inline void
xfq_draw( int kind, int state, int x, int y, int w, int h, long rgb )
{
    mq_style_draw( flx->display, flx->win, flx->gc, kind, state, x, y, w, h, rgb );
}
#endif
