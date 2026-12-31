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
#include <X11/Xatom.h>
#include <X11/Xregion.h>
#include <X11/XKBlib.h>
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

  /* a depth-1 ZPixmap image holds pixel values, whatever the GC's colours
   * (FOX's icon masks: foreground and background both all ones) */
  Pixmap mask = XCreatePixmap (dpy, root, 8, 1, 1);
  GC mgc = XCreateGC (dpy, mask, 0, NULL);
  XSetForeground (dpy, mgc, 0xffffffff);
  XSetBackground (dpy, mgc, 0xffffffff);
  XImage *bits = XCreateImage (dpy, DefaultVisual (dpy, 0), 1, ZPixmap, 0, NULL, 8, 1, 32, 0);
  bits->data = calloc (1, bits->bytes_per_line);
  for (int x = 0; x < 8; x++) XPutPixel (bits, x, 0, x < 4);
  XPutImage (dpy, mask, mgc, bits, 0, 0, 0, 0, 8, 1);
  CHECK (pixel (mask, 1, 0) != 0 && pixel (mask, 6, 0) == 0);

  /* FOX's greyed icon: GXandInverted clears the mask's shape to black,
   * GXor then paints it in the foreground; the rest is left alone */
  XSetForeground (dpy, gc, 0x808080);
  XFillRectangle (dpy, buf, gc, 0, 90, 8, 1);
  XGCValues gv;
  gv.foreground = 0xffffffff; gv.background = 0; gv.function = GXandInverted;
  XChangeGC (dpy, gc, GCForeground | GCBackground | GCFunction, &gv);
  XCopyPlane (dpy, mask, buf, gc, 0, 0, 8, 1, 0, 90, 1);
  CHECK (pixel (buf, 1, 90) == 0x000000 && pixel (buf, 6, 90) == 0x808080);
  gv.foreground = 0x00ff00; gv.function = GXor;
  XChangeGC (dpy, gc, GCForeground | GCFunction, &gv);
  XCopyPlane (dpy, mask, buf, gc, 0, 0, 8, 1, 0, 90, 1);
  CHECK (pixel (buf, 1, 90) == 0x00ff00 && pixel (buf, 6, 90) == 0x808080);
  gv.function = GXcopy;
  XChangeGC (dpy, gc, GCFunction, &gv);

  /* WM_COLORMAP_WINDOWS round trip */
  Window top = XCreateSimpleWindow (dpy, root, 0, 0, 50, 50, 0, 0, 0);
  Window cw[2] = { top, root }, *got = NULL;
  int ncw = 0;
  XSetWMColormapWindows (dpy, top, cw, 2);
  CHECK (XGetWMColormapWindows (dpy, top, &got, &ncw) && ncw == 2 && got[0] == top && got[1] == root);
  XFree (got);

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

  /* ConfigureNotify only when the geometry changes, as from a server:
   * not when a window is created or mapped (FOX hands a child's configure
   * to its target: xfi's main window became 1x1) */
  {
    Window top = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 10, 10, 200, 100, 0, 0, 0xffffff);
    Window kid = XCreateSimpleWindow (dpy, top, 0, 0, 1, 1, 0, 0, 0xffffff);
    XSelectInput (dpy, kid, StructureNotifyMask);
    XMapWindow (dpy, kid);
    XMapWindow (dpy, top);
    XSync (dpy, False);
    int cfg = 0, map = 0;
    XEvent e;
    for (int i = 0; i < 20; i++) {
      while (XCheckWindowEvent (dpy, kid, StructureNotifyMask, &e)) {
        if (e.type == ConfigureNotify) cfg++;
        if (e.type == MapNotify) map++;
      }
      XSync (dpy, False);
    }
    CHECK (map == 1 && cfg == 0);
    XResizeWindow (dpy, kid, 30, 20);
    XSync (dpy, False);
    cfg = 0;
    int w = 0;
    for (int i = 0; i < 20; i++) {
      while (XCheckWindowEvent (dpy, kid, StructureNotifyMask, &e))
        if (e.type == ConfigureNotify) { cfg++; w = e.xconfigure.width; }
      XSync (dpy, False);
    }
    CHECK (cfg == 1 && w == 30);
    XDestroyWindow (dpy, top);
  }

  /* XReparentWindow moves a window under another (Xaw's Viewport puts its
   * child in its clip window) at the place given */
  {
    Window top = XCreateSimpleWindow (dpy, DefaultRootWindow (dpy), 10, 10, 200, 100, 0, 0, 0xffffff);
    Window a = XCreateSimpleWindow (dpy, top, 10, 10, 50, 50, 0, 0, 0xffffff);
    Window b = XCreateSimpleWindow (dpy, top, 100, 20, 50, 50, 0, 0, 0xffffff);
    Window kid = XCreateSimpleWindow (dpy, a, 0, 0, 10, 10, 0, 0, 0xffffff);
    XMapWindow (dpy, kid);
    XMapWindow (dpy, a);
    XMapWindow (dpy, b);
    XMapWindow (dpy, top);
    XReparentWindow (dpy, kid, b, 5, 5);
    XSync (dpy, False);
    int tx = -1, ty = -1;
    Window child;
    XTranslateCoordinates (dpy, kid, top, 0, 0, &tx, &ty, &child);
    CHECK (tx == 105 && ty == 25);
    XDestroyWindow (dpy, top);
  }

  /* XKB: detectable auto-repeat (xfe), versions, keycode to keysym */
  Bool supported = False;
  int major = XkbMajorVersion, minor = XkbMinorVersion;
  CHECK (XkbLibraryVersion (&major, &minor));
  CHECK (XkbQueryExtension (dpy, NULL, NULL, NULL, &major, &minor) && major == XkbMajorVersion);
  CHECK (!XkbGetDetectableAutoRepeat (dpy, &supported) && supported);
  CHECK (XkbSetDetectableAutoRepeat (dpy, True, &supported) && supported);
  CHECK (XkbGetDetectableAutoRepeat (dpy, NULL));
  CHECK (XkbKeycodeToKeysym (dpy, XKeysymToKeycode (dpy, XK_a), 0, 0) == XK_a);
  XkbSetDetectableAutoRepeat (dpy, False, NULL);

  /* keycodes are 8 bits, and every key's comes back as its keysym (FLTK
   * keeps a 256-bit key vector, and reads XKeycodeToKeysym (keycode, 0)) */
  {
    KeySym keys[] = { XK_Tab, XK_Return, XK_Escape, XK_BackSpace, XK_Left, XK_Up, XK_Delete, XK_F1, XK_Shift_L,
                      XK_KP_1, XK_F20, 0x010003b1 /* alpha */, XK_q, XK_udiaeresis };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
      KeyCode kc = XKeysymToKeycode (dpy, keys[i]);
      CHECK (kc >= 8);
      CHECK (XKeycodeToKeysym (dpy, kc, 0) == keys[i]);
    }
    CHECK (XKeysymToKeycode (dpy, XK_Left) != XKeysymToKeycode (dpy, XK_Q));
    CHECK (XKeysymToKeycode (dpy, XK_Tab) == 9);
  }

  /* a window that selected PropertyChangeMask hears of its property
   * changes, with a server time (XView reads the time from one), and
   * XGetWindowAttributes reports the mask selected (XView adds to it) */
  {
    Window w = XCreateSimpleWindow (dpy, root, 0, 0, 20, 20, 0, 0, 0);
    Atom prop = XInternAtom (dpy, "MQ_TEST_PROP", False);
    XEvent e;
    XChangeProperty (dpy, w, prop, XA_STRING, 8, PropModeReplace, (const unsigned char *) "x", 1);
    CHECK (!XCheckTypedWindowEvent (dpy, w, PropertyNotify, &e));
    XSelectInput (dpy, w, KeyPressMask | PropertyChangeMask);
    XWindowAttributes wa;
    CHECK (XGetWindowAttributes (dpy, w, &wa) && wa.your_event_mask == (KeyPressMask | PropertyChangeMask));
    XChangeProperty (dpy, w, prop, XA_STRING, 8, PropModeReplace, NULL, 0);
    CHECK (XCheckTypedWindowEvent (dpy, w, PropertyNotify, &e));
    CHECK (e.xproperty.atom == prop && e.xproperty.state == PropertyNewValue && e.xproperty.time != CurrentTime);
    XDeleteProperty (dpy, w, prop);
    CHECK (XCheckTypedWindowEvent (dpy, w, PropertyNotify, &e) && e.xproperty.state == PropertyDelete);
    XDestroyWindow (dpy, w);
  }

  printf ("xlib: ok\n");
  return 0;
}
