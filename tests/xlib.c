/*
 * Plain Xlib as FLTK (and other toolkits built straight on Xlib) uses it:
 * the GC's protocol defaults (pie slices, not chords), Xlib's public region
 * layout (programs walk r->rects), an XImage the program filled in itself
 * without XInitImage, core font names listed by pattern, the 16-bit text
 * calls, X client libraries a program dlopens itself, and resources freed
 * from exit handlers after our own tables would have been destroyed.
 * Built as plain C, run headless.
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xregion.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit (1); } } while (0)

static Display *dpy;
static Pixmap late;

/* registered before our tables exist, so it runs after their destructors
 * would have (C++ static objects are torn down in reverse order) */
static void free_late (void) { XFreePixmap (dpy, late); }

static unsigned long pixel (Drawable d, int x, int y)
{
  XImage *im = XGetImage (dpy, d, x, y, 1, 1, AllPlanes, ZPixmap);
  unsigned long p = XGetPixel (im, 0, 0) & 0xffffff;
  XDestroyImage (im);
  return p;
}

int main (void)
{
  atexit (free_late);
  dpy = XOpenDisplay (NULL);
  CHECK (dpy);
  Window root = DefaultRootWindow (dpy);
  int depth = DefaultDepth (dpy, DefaultScreen (dpy));
  Pixmap buf = XCreatePixmap (dpy, root, 100, 100, depth);
  late = XCreatePixmap (dpy, root, 4, 4, depth);
  GC gc = XCreateGC (dpy, buf, 0, NULL);

  /* a new GC fills arcs as pie slices: a quarter pie from -45 to 45 degrees
   * covers points near the centre, which a chord would leave out */
  XSetForeground (dpy, gc, 0xffffff);
  XFillRectangle (dpy, buf, gc, 0, 0, 100, 100);
  XSetForeground (dpy, gc, 0x000000);
  XFillArc (dpy, buf, gc, 0, 0, 60, 60, 315 * 64, 90 * 64);
  CHECK (pixel (buf, 40, 30) == 0x000000);
  CHECK (pixel (buf, 20, 30) == 0xffffff);
  XGCValues v;
  XGetGCValues (dpy, gc, GCArcMode | GCCapStyle, &v);
  CHECK (v.arc_mode == ArcPieSlice);
  CHECK (v.cap_style == CapButt);

  /* regions keep Xlib's own fields current */
  Region r = XCreateRegion ();
  XRectangle a = { 10, 10, 20, 20 }, b = { 50, 10, 20, 20 };
  XUnionRectWithRegion (&a, r, r);
  XUnionRectWithRegion (&b, r, r);
  CHECK (r->numRects == 2);
  CHECK (r->extents.x1 == 10 && r->extents.x2 == 70 && r->extents.y1 == 10 && r->extents.y2 == 30);
  CHECK (r->rects[1].x1 == 50 && r->rects[1].x2 == 70);
  Region s = XCreateRegion ();
  XRectangle c = { 0, 0, 60, 100 };
  XUnionRectWithRegion (&c, s, s);
  XIntersectRegion (r, s, r);
  CHECK (r->numRects == 2 && r->rects[1].x2 == 60);
  XOffsetRegion (r, 5, 0);
  CHECK (r->extents.x1 == 15);
  XDestroyRegion (r);
  XDestroyRegion (s);

  /* an XImage set up by hand (FLTK's draw_image) */
  unsigned int data[4] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff };
  XImage im;
  memset (&im, 0, sizeof im);
  im.width = 2; im.height = 2; im.format = ZPixmap; im.data = (char *) data;
  im.byte_order = LSBFirst; im.bitmap_unit = 32; im.bitmap_bit_order = LSBFirst;
  im.bitmap_pad = 32; im.depth = 24; im.bits_per_pixel = 32; im.bytes_per_line = 8;
  im.red_mask = 0xff0000; im.green_mask = 0xff00; im.blue_mask = 0xff;
  XPutImage (dpy, buf, gc, &im, 0, 0, 80, 80, 2, 2);
  CHECK (pixel (buf, 80, 80) == 0xff0000);
  CHECK (pixel (buf, 81, 81) == 0xffffff);

  /* core font names by pattern, as FLTK lists sizes */
  int n = 0;
  char **names = XListFonts (dpy, "-*-helvetica-medium-r-normal--*", 200, &n);
  CHECK (names && n > 5);
  for (int i = 0; i < n; i++) CHECK (strstr (names[i], "helvetica-medium-r-normal"));
  XFreeFontNames (names);
  XFontStruct *f = XLoadQueryFont (dpy, "-*-helvetica-medium-r-normal--14-*-*-*-*-*-iso8859-1");
  CHECK (f);

  /* 16-bit text measures as the 8-bit text */
  XChar2b wide[3] = { { 0, 'a' }, { 0, 'b' }, { 0, 'c' } };
  int dir, asc, desc;
  XCharStruct o8, o16;
  XTextExtents (f, "abc", 3, &dir, &asc, &desc, &o8);
  XTextExtents16 (f, wide, 3, &dir, &asc, &desc, &o16);
  CHECK (o8.width > 0 && o8.width == o16.width);
  CHECK (XTextWidth16 (f, wide, 3) == o8.width);

  /* X extension libraries are not offered to the program: their calls
   * would go to a real X server with our Display */
  CHECK (dlopen ("libXrandr.so.2", RTLD_LAZY) == NULL);
  CHECK (dlopen ("libXinerama.so.1", RTLD_LAZY) == NULL);

  printf ("xlib: ok\n");
  return 0;
}
