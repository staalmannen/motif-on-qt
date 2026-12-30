/* motif-on-qt: Qt's style for libolgx (XView's OPEN LOOK drawing).
 * The replacement files in src/xview_qt/ rename the genuine drawing
 * function to xvq_own_<name> and put one in front of it that draws with
 * Qt's style (include/mq_style.h), or calls the genuine one when the
 * environment asks for XView's own look (MOTIFQT_TOOLKIT_LOOK=1) and for
 * menu items, which XView's menus draw themselves. */
#ifndef XVQ_H
#define XVQ_H

#include <mq_style.h>

static int
xvq_look (void)
{
  return mq_use_qt_style ();
}

static GC
xvq_gc (Graphics_info *info)
{
  if (!info->gc_rec[OLGX_BLACK])
    olgx_initialise_gcrec (info, OLGX_BLACK);
  return info->gc_rec[OLGX_BLACK]->gc;
}

static void
xvq_draw (Graphics_info *info, Window win, int kind, int state, int x, int y, int w, int h)
{
  if (w > 0 && h > 0)
    mq_style_draw (info->dpy, win, xvq_gc (info), kind, state, x, y, w, h, -1);
}

/* olgx_draw_text in Qt's disabled text colour (XView's own greying is a
 * stipple over the whole control) */
static void
xvq_draw_text (Graphics_info *info, Window win, void *label, int x, int y, int max_width, int state)
{
  if (state & OLGX_INACTIVE) {
    static unsigned long pixel;
    static Display *pixel_dpy;
    XGCValues old;
    GC gc;

    if (!info->gc_rec[OLGX_TEXTGC])
      olgx_initialise_gcrec (info, OLGX_TEXTGC);
    gc = info->gc_rec[OLGX_TEXTGC]->gc;
    if (pixel_dpy != info->dpy) {
      unsigned int rgb = mq_style_palette (MQ_PALETTE_DISABLED_TEXT);
      XColor c;

      c.red = ((rgb >> 16) & 0xff) * 257;
      c.green = ((rgb >> 8) & 0xff) * 257;
      c.blue = (rgb & 0xff) * 257;
      c.flags = DoRed | DoGreen | DoBlue;
      XAllocColor (info->dpy, DefaultColormap (info->dpy, DefaultScreen (info->dpy)), &c);
      pixel = c.pixel;
      pixel_dpy = info->dpy;
    }
    XGetGCValues (info->dpy, gc, GCForeground, &old);
    XSetForeground (info->dpy, gc, pixel);
    olgx_draw_text (info, win, label, x, y, max_width, state & ~OLGX_INACTIVE);
    XSetForeground (info->dpy, gc, old.foreground);
  } else
    olgx_draw_text (info, win, label, x, y, max_width, state);
}

/* OLGX_INACTIVE / INVOKED / DEFAULT as Qt's states */
static int
xvq_state (int state)
{
  return (state & OLGX_INACTIVE ? MQ_STYLE_DISABLED : 0)
         | (state & OLGX_INVOKED ? MQ_STYLE_SUNKEN : 0);
}

#endif
