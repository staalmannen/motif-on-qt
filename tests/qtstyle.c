/* Qt's style drawing and palette for toolkits on our Xlib (include/mq_style.h) */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <mq_style.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); exit (1); } } while (0)

static unsigned px (XImage *im, int x, int y) { return XGetPixel (im, x, y) & 0xffffff; }

int main (void)
{
  Display *dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  int scr = DefaultScreen (dpy);
  Pixmap pm = XCreatePixmap (dpy, DefaultRootWindow (dpy), 200, 100, DefaultDepth (dpy, scr));
  GC gc = XCreateGC (dpy, pm, 0, NULL);
  /* the GC's own colours must not leak into the style's drawing */
  XSetForeground (dpy, gc, 0x000000);
  XFillRectangle (dpy, pm, gc, 0, 0, 200, 100);
  unsigned base = mq_style_palette (MQ_PALETTE_BASE), window = mq_style_palette (MQ_PALETTE_WINDOW);
  CHECK (base != window || base != 0);
  mq_style_draw (dpy, pm, gc, MQ_STYLE_FIELD, 0, 10, 10, 80, 30, -1);
  mq_style_draw (dpy, pm, gc, MQ_STYLE_BUTTON, 0, 110, 10, 80, 30, -1);
  mq_style_draw (dpy, pm, gc, MQ_STYLE_PANEL, 0, 10, 60, 80, 30, 0x00ff00);
  /* clipped: nothing outside the GC's clip */
  XRectangle r = { 110, 60, 40, 30 };
  XSetClipRectangles (dpy, gc, 0, 0, &r, 1, Unsorted);
  mq_style_draw (dpy, pm, gc, MQ_STYLE_PANEL, 0, 110, 60, 80, 30, 0xff0000);
  XImage *im = XGetImage (dpy, pm, 0, 0, 200, 100, AllPlanes, ZPixmap);
  CHECK (im);
  CHECK (px (im, 50, 25) == base);           /* the field's inside is the base colour */
  CHECK (px (im, 150, 25) != 0x000000);      /* the button is drawn */
  CHECK (px (im, 50, 75) == 0x00ff00);       /* the toolkit's colour */
  CHECK (px (im, 130, 75) == 0xff0000);
  CHECK (px (im, 170, 75) == 0x000000);      /* outside the clip */
  CHECK (px (im, 5, 5) == 0x000000);         /* outside every element */
  XDestroyImage (im);
  /* a scroll bar: the thumb where the toolkit has it (rows 40-79 of a
   * 15-wide bar), the groove differs from it */
  XSetClipMask (dpy, gc, None);
  Pixmap sb = XCreatePixmap (dpy, DefaultRootWindow (dpy), 15, 300, DefaultDepth (dpy, scr));
  XFillRectangle (dpy, sb, gc, 0, 0, 15, 300);
  mq_style_draw_scrollbar (dpy, sb, gc, 0, 0, 15, 300, 1, 40, 40, 0, 0);
  im = XGetImage (dpy, sb, 0, 0, 15, 300, AllPlanes, ZPixmap);
  CHECK (im);
  unsigned thumb = px (im, 7, 60), groove = px (im, 7, 150);
  CHECK (thumb != 0x000000 && groove != 0x000000);
  CHECK (thumb != groove);
  CHECK (px (im, 7, 100) == groove);
  XDestroyImage (im);
  /* a slider: the handle follows the toolkit's centre */
  Pixmap sl = XCreatePixmap (dpy, DefaultRootWindow (dpy), 200, 60, DefaultDepth (dpy, scr));
  unsigned at50[2], at150[2];
  for (int i = 0; i < 2; i++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 30);
    mq_style_draw_slider (dpy, sl, gc, 0, 0, 200, 30, 0, i ? 150 : 50, 0, 0, 0);
    im = XGetImage (dpy, sl, 0, 0, 200, 30, AllPlanes, ZPixmap);
    CHECK (im);
    at50[i] = px (im, 50, 15); at150[i] = px (im, 150, 15);
    XDestroyImage (im);
  }
  CHECK (at50[0] != at50[1]);
  CHECK (at150[0] != at150[1]);
  /* a progress bar: empty and full differ in the middle */
  unsigned mid[2];
  for (int i = 0; i < 2; i++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 30);
    mq_style_draw_progress (dpy, sl, gc, 0, 0, 200, 30, 0, i ? 10000 : 0, NULL, 0);
    im = XGetImage (dpy, sl, 0, 0, 200, 30, AllPlanes, ZPixmap);
    CHECK (im);
    mid[i] = px (im, 100, 15);
    XDestroyImage (im);
  }
  CHECK (mid[0] != mid[1]);

  /* a menu bar title: open differs from closed */
  unsigned ti[2];
  for (int i = 0; i < 2; i++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 30);
    mq_style_draw (dpy, sl, gc, MQ_STYLE_MENU_BAR_ITEM, i ? MQ_STYLE_ON : 0, 10, 2, 60, 24, -1);
    im = XGetImage (dpy, sl, 0, 0, 200, 30, AllPlanes, ZPixmap);
    CHECK (im);
    ti[i] = px (im, 40, 14);
    XDestroyImage (im);
  }
  CHECK (ti[0] != ti[1]);

  /* the focus frame, tool bar handle, size grip and separator each draw
     something on a plain background */
  int kinds[] = { MQ_STYLE_FOCUS_RECT, MQ_STYLE_TOOLBAR_HANDLE, MQ_STYLE_SIZE_GRIP, MQ_STYLE_SEPARATOR,
                  MQ_STYLE_MDI_CLOSE };
  for (int k = 0; k < 5; k++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 30);
    im = XGetImage (dpy, sl, 0, 0, 40, 30, AllPlanes, ZPixmap);
    unsigned before = 0;
    for (int yy = 0; yy < 30; yy++) for (int xx = 0; xx < 40; xx++) before += px (im, xx, yy) & 0xff;
    XDestroyImage (im);
    mq_style_draw (dpy, sl, gc, kinds[k], 0, 2, 2, kinds[k] == MQ_STYLE_FOCUS_RECT || kinds[k] == MQ_STYLE_SIZE_GRIP || kinds[k] == MQ_STYLE_MDI_CLOSE ? 30 : 8, 24, -1);
    im = XGetImage (dpy, sl, 0, 0, 40, 30, AllPlanes, ZPixmap);
    CHECK (im);
    unsigned after = 0;
    for (int yy = 0; yy < 30; yy++) for (int xx = 0; xx < 40; xx++) after += px (im, xx, yy) & 0xff;
    XDestroyImage (im);
    if (before == after) fprintf (stderr, "kind %d drew nothing\n", kinds[k]);
    CHECK (before != after);
  }

  /* branch indicators open and closed, and dials at two angles, differ
     (by a position-weighted sum: the same pixels can land elsewhere) */
  unsigned long hs[4];
  XSetForeground (dpy, gc, 0xffffff);   /* Qt's dark arrows need a light ground */
  for (int k = 0; k < 4; k++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 60);
    if (k < 2) mq_style_draw (dpy, sl, gc, MQ_STYLE_BRANCH, k ? MQ_STYLE_ON : 0, 4, 4, 15, 15, -1);
    else mq_style_draw_dial (dpy, sl, gc, 0, 0, 60, 60, k == 2 ? 45 : 315, 0);
    im = XGetImage (dpy, sl, 0, 0, 60, 60, AllPlanes, ZPixmap);
    CHECK (im);
    hs[k] = 0;
    for (int yy = 0; yy < 60; yy++) for (int xx = 0; xx < 60; xx++)
      hs[k] += (unsigned long) (px (im, xx, yy) & 0xff) * (unsigned long) (yy * 61 + xx + 1);
    XDestroyImage (im);
  }
  CHECK (hs[0] != hs[1]);
  CHECK (hs[2] != hs[3]);
  /* a sub-window title bar: active differs from inactive */
  unsigned tb[2];
  for (int k = 0; k < 2; k++) {
    XFillRectangle (dpy, sl, gc, 0, 0, 200, 60);
    mq_style_draw_title_bar (dpy, sl, gc, 0, 0, 200, 20, k ? MQ_STYLE_ON : 0, MQ_TITLE_BAR, 0, 0, 0, 0);
    im = XGetImage (dpy, sl, 0, 0, 200, 60, AllPlanes, ZPixmap);
    CHECK (im);
    tb[k] = px (im, 100, 10);
    XDestroyImage (im);
  }
  CHECK (tb[0] != tb[1]);
  XSetForeground (dpy, gc, 0);
  printf ("ok\n");
  return 0;
}
