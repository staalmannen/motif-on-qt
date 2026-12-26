/* Xft on Qt: fonts from fontconfig patterns, extents that agree with what
 * is drawn, clipping, colours, font lists. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf (stderr, "xft: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

/* dark pixels of the pixmap inside / outside a box */
static void ink (Display *d, Pixmap p, int w, int h, int bx, int by, int bw, int bh, int *in, int *out)
{
  XImage *im = XGetImage (d, p, 0, 0, w, h, AllPlanes, ZPixmap);
  *in = *out = 0;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if ((XGetPixel (im, x, y) & 0xff) < 0x80) {
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) (*in)++;
        else (*out)++;
      }
  XDestroyImage (im);
}

int main (void)
{
  Display *d = XOpenDisplay (NULL);
  int s = DefaultScreen (d);
  Visual *v = DefaultVisual (d, s);
  Colormap cm = DefaultColormap (d, s);
  CHECK (XftInit (NULL));
  CHECK (XftGetVersion () == XftVersion);

  XftFont *f = XftFontOpenName (d, s, "sans-16");
  CHECK (f != NULL);
  if (!f) return 1;
  CHECK (f->ascent > 8 && f->descent > 0);
  CHECK (f->height > f->ascent);   /* Xft: the line spacing, may be < ascent + descent */
  CHECK (f->pattern != NULL && f->charset != NULL);
  CHECK (XftCharExists (d, f, 'A'));
  CHECK (XftCharIndex (d, f, 'A') != 0);

  /* the same face as fontconfig matched: its pixel size is the pattern's */
  double px = 0;
  CHECK (FcPatternGetDouble (f->pattern, FC_PIXEL_SIZE, 0, &px) == FcResultMatch && px > 15);

  XGlyphInfo m, i, mi, one;
  XftTextExtents8 (d, f, (const FcChar8 *) "MMMM", 4, &m);
  XftTextExtents8 (d, f, (const FcChar8 *) "iiii", 4, &i);
  CHECK (m.xOff > i.xOff && m.width > i.width);
  XftTextExtents8 (d, f, (const FcChar8 *) "M", 1, &one);
  CHECK (m.xOff == 4 * one.xOff);   /* whole-pixel advances add up */
  XftTextExtentsUtf8 (d, f, (const FcChar8 *) "Mi", 2, &mi);
  XGlyphInfo mi8;
  XftTextExtents8 (d, f, (const FcChar8 *) "Mi", 2, &mi8);
  CHECK (mi.xOff == mi8.xOff);
  XftTextExtentsUtf8 (d, f, (const FcChar8 *) "\xc3\xa9", 2, &one);   /* é: one glyph */
  CHECK (one.xOff > 0 && one.width > 0);

  /* drawn ink lies in the box the extents give */
  int W = 120, H = 40, in, out;
  Pixmap p = XCreatePixmap (d, RootWindow (d, s), W, H, DefaultDepth (d, s));
  GC gc = XCreateGC (d, p, 0, NULL);
  XSetForeground (d, gc, WhitePixel (d, s));
  XFillRectangle (d, p, gc, 0, 0, W, H);
  XftDraw *xd = XftDrawCreate (d, p, v, cm);
  CHECK (XftDrawDrawable (xd) == p);
  XRenderColor black = { 0, 0, 0, 0xffff };
  XftColor col;
  CHECK (XftColorAllocValue (d, v, cm, &black, &col));
  CHECK (col.pixel == BlackPixel (d, s));
  int x = 10, y = 30;
  XftDrawString8 (xd, &col, f, x, y, (const FcChar8 *) "MMMM", 4);
  ink (d, p, W, H, x - m.x - 1, y - m.y - 1, m.width + 2, m.height + 2, &in, &out);
  CHECK (in > 20);
  CHECK (out == 0);

  /* clipped away: nothing */
  XFillRectangle (d, p, gc, 0, 0, W, H);
  XRectangle r = { 0, 0, 5, 5 };
  XftDrawSetClipRectangles (xd, 0, 0, &r, 1);
  XftDrawStringUtf8 (xd, &col, f, x, y, (const FcChar8 *) "MMMM", 4);
  ink (d, p, W, H, 0, 0, 0, 0, &in, &out);
  CHECK (in + out == 0);
  /* a region clip lets half through */
  Region rg = XCreateRegion ();
  XRectangle left = { 0, 0, (unsigned short) (x + m.xOff / 2), H };
  XUnionRectWithRegion (&left, rg, rg);
  XftDrawSetClip (xd, rg);
  XftDrawString8 (xd, &col, f, x, y, (const FcChar8 *) "MMMM", 4);
  ink (d, p, W, H, 0, 0, x + m.xOff / 2, H, &in, &out);
  CHECK (in > 10 && out == 0);
  XftDrawSetClip (xd, NULL);
  XftDrawRect (xd, &col, 100, 0, 10, 10);
  ink (d, p, W, H, 100, 0, 10, 10, &in, &out);
  CHECK (in == 100);

  /* glyph by glyph, as st draws: the same advances and ink */
  FT_UInt gm = XftCharIndex (d, f, 'M');
  FT_UInt g4[4] = { gm, gm, gm, gm };
  XGlyphInfo ge;
  XftGlyphExtents (d, f, g4, 4, &ge);
  CHECK (ge.xOff == m.xOff);
  XFillRectangle (d, p, gc, 0, 0, W, H);
  XftGlyphFontSpec spec[2] = { { f, gm, (short) x, (short) y }, { f, gm, (short) (x + one.xOff + 30), (short) y } };
  XftDrawGlyphFontSpec (xd, &col, spec, 2);
  ink (d, p, W, H, 0, 0, x + 40, H, &in, &out);
  CHECK (in > 5 && out > 5);

  FcPattern *xp = XftXlfdParse ("-misc-fixed-bold-r-normal--13-120-75-75-c-70-iso8859-1", False, False);
  CHECK (xp != NULL);
  if (xp) {
    FcChar8 *fam = NULL;
    double xps = 0;
    int wt = 0;
    CHECK (FcPatternGetString (xp, FC_FAMILY, 0, &fam) == FcResultMatch && !strcmp ((char *) fam, "fixed"));
    CHECK (FcPatternGetDouble (xp, FC_PIXEL_SIZE, 0, &xps) == FcResultMatch && xps == 13);
    CHECK (FcPatternGetInteger (xp, FC_WEIGHT, 0, &wt) == FcResultMatch && wt == FC_WEIGHT_BOLD);
    FcPatternDestroy (xp);
  }
  CHECK (XftXlfdParse ("sans-12", False, False) == NULL);

  XftColor red;
  CHECK (XftColorAllocName (d, v, cm, "red", &red));
  CHECK (red.color.red == 0xffff && red.color.green == 0);

  /* lists and other ways to open */
  FcFontSet *fs = XftListFonts (d, s, NULL, FC_FAMILY, NULL);
  CHECK (fs && fs->nfont > 0);
  if (fs) FcFontSetDestroy (fs);
  XftFont *g = XftFontOpen (d, s, FC_FAMILY, FcTypeString, "monospace", FC_PIXEL_SIZE, FcTypeDouble, 12.0, NULL);
  CHECK (g != NULL);
  if (g) {
    XGlyphInfo a, b;
    XftTextExtents8 (d, g, (const FcChar8 *) "i", 1, &a);
    XftTextExtents8 (d, g, (const FcChar8 *) "M", 1, &b);
    CHECK (a.xOff == b.xOff);   /* monospaced */
    XftFontClose (d, g);
  }
  XftDrawDestroy (xd);
  XftFontClose (d, f);
  if (!failures) printf ("xft: ok\n");
  return failures != 0;
}
