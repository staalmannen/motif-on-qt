/* motif-on-qt: Qt's style for libolgx (XView's OPEN LOOK drawing).
 * The replacement files in src/xview_qt/ draw every control, menu item,
 * pushpin, drop target and resize corner with Qt's style
 * (include/mq_style.h); the genuine OPEN LOOK drawing is gone. */
#ifndef XVQ_H
#define XVQ_H

#include <mq_style.h>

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

/* a pixel for one of Qt's palette roles (MQ_PALETTE_*) */
static unsigned long
xvq_pixel (Graphics_info *info, int role)
{
  unsigned int rgb = mq_style_palette (role);
  XColor c;

  c.red = ((rgb >> 16) & 0xff) * 257;
  c.green = ((rgb >> 8) & 0xff) * 257;
  c.blue = (rgb & 0xff) * 257;
  c.flags = DoRed | DoGreen | DoBlue;
  XAllocColor (info->dpy, DefaultColormap (info->dpy, DefaultScreen (info->dpy)), &c);
  return c.pixel;
}

/* sets the text GC's colour to a palette role, returning the old one */
static unsigned long
xvq_text_colour (Graphics_info *info, int role)
{
  XGCValues old;
  GC gc;

  if (!info->gc_rec[OLGX_TEXTGC])
    olgx_initialise_gcrec (info, OLGX_TEXTGC);
  gc = info->gc_rec[OLGX_TEXTGC]->gc;
  XGetGCValues (info->dpy, gc, GCForeground, &old);
  XSetForeground (info->dpy, gc, xvq_pixel (info, role));
  return old.foreground;
}

static void
xvq_text_colour_restore (Graphics_info *info, unsigned long pixel)
{
  XSetForeground (info->dpy, info->gc_rec[OLGX_TEXTGC]->gc, pixel);
}

/* olgx_draw_text in Qt's disabled text colour (XView's own greying is a
 * stipple over the whole control) */
static void
xvq_draw_text (Graphics_info *info, Window win, void *label, int x, int y, int max_width, int state)
{
  if (state & OLGX_INACTIVE) {
    unsigned long old = xvq_text_colour (info, MQ_PALETTE_DISABLED_TEXT);

    olgx_draw_text (info, win, label, x, y, max_width, state & ~OLGX_INACTIVE);
    xvq_text_colour_restore (info, old);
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
