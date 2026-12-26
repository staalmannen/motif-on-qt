/* Xft (X FreeType interface) on Qt.
 *
 * Patterns, matching and font lists are the real fontconfig's (it is an
 * ordinary library, not part of X); the font fontconfig matched is loaded
 * into Qt from its file, so a program gets the same face and size it would
 * get from the real Xft, and text is drawn with QPainter into our drawables.
 */
#include "private.h"
#include <X11/Xft/Xft.h>
#include <cstdarg>

namespace {

struct MqXftFont {
  XftFont pub;           /* first: programs read ascent, descent, height ... */
  QFont font;
  QRawFont raw;
  int refs = 1;
};

struct MqXftDraw {
  Display *dpy;
  Drawable drawable;
  Visual *visual;
  Colormap colormap;
  bool clipped = false;
  QRegion clip;
};

MqXftFont *F (XftFont *f) { return reinterpret_cast<MqXftFont *> (f); }

/* the Qt family for a font file, loaded once */
QString family_for_file (const QString &file, int index)
{
  static QHash<QString, QString> &cache = *new QHash<QString, QString>;
  QString key = file + QLatin1Char ('#') + QString::number (index);
  auto it = cache.constFind (key);
  if (it != cache.constEnd ()) return *it;
  QString fam;
  int id = QFontDatabase::addApplicationFont (file);
  if (id >= 0) {
    QStringList fams = QFontDatabase::applicationFontFamilies (id);
    if (!fams.isEmpty ()) fam = fams.value (qMin (index, (int) fams.size () - 1));
  }
  cache.insert (key, fam);
  return fam;
}

QFont qfont_for_pattern (FcPattern *p)
{
  QFont f;
  FcChar8 *s = nullptr;
  int index = 0;
  FcPatternGetInteger (p, FC_INDEX, 0, &index);
  QString fam;
  if (FcPatternGetString (p, FC_FILE, 0, &s) == FcResultMatch)
    fam = family_for_file (QString::fromUtf8 ((const char *) s), index);
  if (fam.isEmpty () && FcPatternGetString (p, FC_FAMILY, 0, &s) == FcResultMatch)
    fam = QString::fromUtf8 ((const char *) s);
  if (!fam.isEmpty ()) f.setFamily (fam);
  if (FcPatternGetString (p, FC_STYLE, 0, &s) == FcResultMatch)
    f.setStyleName (QString::fromUtf8 ((const char *) s));

  double px = 0, pt = 0, dpi = 75;
  if (FcPatternGetDouble (p, FC_PIXEL_SIZE, 0, &px) != FcResultMatch) {
    FcPatternGetDouble (p, FC_DPI, 0, &dpi);
    if (FcPatternGetDouble (p, FC_SIZE, 0, &pt) == FcResultMatch) px = pt * dpi / 72.0;
  }
  f.setPixelSize (qMax (1, qRound (px > 0 ? px : 12)));

  int w;
  if (FcPatternGetInteger (p, FC_WEIGHT, 0, &w) == FcResultMatch)
    f.setWeight (QFont::Weight (qBound (1, (int) FcWeightToOpenTypeDouble (w), 1000)));
  int slant;
  if (FcPatternGetInteger (p, FC_SLANT, 0, &slant) == FcResultMatch)
    f.setStyle (slant >= FC_SLANT_OBLIQUE ? QFont::StyleOblique : slant >= FC_SLANT_ITALIC ? QFont::StyleItalic : QFont::StyleNormal);
  FcBool aa = FcTrue;
  if (FcPatternGetBool (p, FC_ANTIALIAS, 0, &aa) == FcResultMatch && !aa)
    f.setStyleStrategy (QFont::NoAntialias);
  return f;
}

/* the glyphs of a string and their pen positions, at whole pixels as
 * FreeType's hinted advances are: extents and drawing agree */
struct Run {
  QList<quint32> glyphs;
  QList<QPointF> pos;
  int advance = 0;
  bool ok = false;
};

Run layout (MqXftFont *f, const QString &text)
{
  Run r;
  if (!f->raw.isValid ()) return r;
  r.glyphs = f->raw.glyphIndexesForString (text);
  if (r.glyphs.contains (0u) && !text.isEmpty ()) return r;   /* a fallback font: let Qt place it */
  QList<QPointF> adv = f->raw.advancesForGlyphIndexes (r.glyphs);
  int x = 0;
  for (int i = 0; i < r.glyphs.size (); i++) {
    r.pos << QPointF (x, 0);
    x += qRound (adv.value (i).x ());
  }
  r.advance = x;
  r.ok = true;
  return r;
}

void extents (XftFont *pub, const QString &text, XGlyphInfo *gi)
{
  MqXftFont *f = F (pub);
  QFontMetrics fm (f->font);
  Run r = layout (f, text);
  int adv = r.ok ? r.advance : fm.horizontalAdvance (text);
  QRect ink = text.isEmpty () ? QRect () : fm.tightBoundingRect (text);
  gi->width = (unsigned short) qMax (0, ink.width ());
  gi->height = (unsigned short) qMax (0, ink.height ());
  gi->x = (short) -ink.x ();
  gi->y = (short) -ink.y ();
  gi->xOff = (short) adv;
  gi->yOff = 0;
}

void draw_string (XftDraw *xd, const XftColor *color, XftFont *pub, int x, int y, const QString &text)
{
  auto *d = reinterpret_cast<MqXftDraw *> (xd);
  if (!d || !pub || text.isEmpty ()) return;
  QImage *img = mq_window_image (d->drawable, true);
  if (!img) return;
  MqXftFont *f = F (pub);
  {
    QPainter p (img);
    if (d->clipped) p.setClipRegion (d->clip);
    const XRenderColor &c = color->color;
    QColor qc (c.red >> 8, c.green >> 8, c.blue >> 8, c.alpha >> 8);
    p.setPen (qc);
    p.setFont (f->font);
    Run r = layout (f, text);
    if (!r.ok) p.drawText (x, y, text);
    else {
      QGlyphRun run;
      run.setRawFont (f->raw);
      run.setGlyphIndexes (r.glyphs);
      run.setPositions (r.pos);
      p.drawGlyphRun (QPointF (x, y), run);
    }
  }
  mq_window_flush (d->drawable);
}

/* glyphs at given positions, each in its own font (st draws so) */
struct Placed { XftFont *font; quint32 glyph; int x, y; };

void draw_placed (XftDraw *xd, const XftColor *color, const QList<Placed> &gl)
{
  auto *d = reinterpret_cast<MqXftDraw *> (xd);
  if (!d || gl.isEmpty ()) return;
  QImage *img = mq_window_image (d->drawable, true);
  if (!img) return;
  {
    QPainter p (img);
    if (d->clipped) p.setClipRegion (d->clip);
    const XRenderColor &c = color->color;
    p.setPen (QColor (c.red >> 8, c.green >> 8, c.blue >> 8, c.alpha >> 8));
    for (int i = 0; i < gl.size ();) {
      XftFont *font = gl[i].font;
      QGlyphRun run;
      QList<quint32> ids;
      QList<QPointF> pos;
      for (; i < gl.size () && gl[i].font == font; i++) {
        ids << gl[i].glyph;
        pos << QPointF (gl[i].x, gl[i].y);
      }
      if (!font || !F (font)->raw.isValid ()) continue;
      run.setRawFont (F (font)->raw);
      run.setGlyphIndexes (ids);
      run.setPositions (pos);
      p.drawGlyphRun (QPointF (0, 0), run);
    }
  }
  mq_window_flush (d->drawable);
}

QList<Placed> advance_glyphs (XftFont *pub, int x, int y, const FT_UInt *glyphs, int n)
{
  QList<Placed> gl;
  if (!pub) return gl;
  QList<quint32> ids;
  for (int i = 0; i < n; i++) ids << glyphs[i];
  QList<QPointF> adv = F (pub)->raw.advancesForGlyphIndexes (ids);
  for (int i = 0; i < n; i++) {
    gl << Placed { pub, ids[i], x, y };
    x += qRound (adv.value (i).x ());
  }
  return gl;
}

QString latin1 (const FcChar8 *s, int len) { return QString::fromLatin1 ((const char *) s, len); }
QString utf8 (const FcChar8 *s, int len) { return QString::fromUtf8 ((const char *) s, len); }
QString utf16 (const FcChar8 *s, FcEndian e, int len)
{
  QString t;
  for (int i = 0; i + 1 < len; i += 2)
    t += QChar (e == FcEndianBig ? (s[i] << 8) | s[i + 1] : s[i] | (s[i + 1] << 8));
  return t;
}
QString ucs4 (const FcChar32 *s, int len) { return QString::fromUcs4 ((const char32_t *) s, len); }
QString ucs2 (const FcChar16 *s, int len)
{
  QString t;
  for (int i = 0; i < len; i++) t += QChar (s[i]);
  return t;
}

} // namespace

extern "C" {

/* ---- library ---------------------------------------------------------- */
FcBool XftInit (_Xconst char *) { return FcInit (); }
int XftGetVersion (void) { return XftVersion; }
FcBool XftInitFtLibrary (void) { return FcTrue; }
FcBool XftDefaultHasRender (Display *) { return True; }
FcBool XftDefaultSet (Display *, FcPattern *) { return True; }

/* as Xft: the screen's resolution unless the pattern names one */
void XftDefaultSubstitute (Display *dpy, int screen, FcPattern *pattern)
{
  FcValue v;
  if (FcPatternGet (pattern, FC_DPI, 0, &v) == FcResultNoMatch) {
    double dpi = 75;
    if (dpy && DisplayHeightMM (dpy, screen) > 0)
      dpi = DisplayHeight (dpy, screen) * 25.4 / DisplayHeightMM (dpy, screen);
    FcPatternAddDouble (pattern, FC_DPI, dpi);
  }
  if (FcPatternGet (pattern, FC_ANTIALIAS, 0, &v) == FcResultNoMatch)
    FcPatternAddBool (pattern, FC_ANTIALIAS, FcTrue);
  FcDefaultSubstitute (pattern);
}

/* ---- names and patterns: fontconfig's ---------------------------------- */
FcPattern *XftNameParse (_Xconst char *name) { return FcNameParse ((const FcChar8 *) name); }
FcBool XftNameUnparse (FcPattern *pat, char *dest, int len)
{
  FcChar8 *s = FcNameUnparse (pat);
  if (!s) return FcFalse;
  bool fits = (int) strlen ((char *) s) < len;
  if (fits) strcpy (dest, (char *) s);
  free (s);
  return fits;
}

FcPattern *XftFontMatch (Display *dpy, int screen, _Xconst FcPattern *pattern, FcResult *result)
{
  FcPattern *p = FcPatternDuplicate (pattern);
  if (!p) return nullptr;
  FcConfigSubstitute (nullptr, p, FcMatchPattern);
  XftDefaultSubstitute (dpy, screen, p);
  FcPattern *m = FcFontMatch (nullptr, p, result);
  FcPatternDestroy (p);
  return m;
}

/* XftListFonts (dpy, screen, pattern elements..., NULL, objects..., NULL) */
FcFontSet *XftListFonts (Display *, int screen, ...)
{
  va_list va;
  va_start (va, screen);
  FcPattern *p = FcPatternVaBuild (nullptr, va);
  const char *first = va_arg (va, const char *);
  FcObjectSet *os = FcObjectSetVaBuild (first, va);
  va_end (va);
  FcFontSet *fs = (p && os) ? FcFontList (nullptr, p, os) : nullptr;
  if (os) FcObjectSetDestroy (os);
  if (p) FcPatternDestroy (p);
  return fs;
}

/* ---- fonts ------------------------------------------------------------ */
XftFont *XftFontOpenPattern (Display *, FcPattern *pattern)
{
  if (!pattern) return nullptr;
  auto *f = new MqXftFont;
  f->font = qfont_for_pattern (pattern);
  f->raw = QRawFont::fromFont (f->font);
  /* as Xft: ascent and descent rounded up, height the face's line spacing
   * (it can be less than the two together) */
  QFontMetricsF fm (f->font);
  f->pub.ascent = qCeil (fm.ascent ());
  f->pub.descent = qCeil (fm.descent ());
  f->pub.height = qRound (fm.lineSpacing ());
  f->pub.max_advance_width = qRound (fm.maxWidth ());
  FcCharSet *cs = nullptr;
  if (FcPatternGetCharSet (pattern, FC_CHARSET, 0, &cs) == FcResultMatch) f->pub.charset = FcCharSetCopy (cs);
  else f->pub.charset = FcCharSetCreate ();
  f->pub.pattern = pattern;   /* the font owns it now, as in Xft */
  return &f->pub;
}

XftFont *XftFontOpenName (Display *dpy, int screen, _Xconst char *name)
{
  FcPattern *p = FcNameParse ((const FcChar8 *) name);
  if (!p) return nullptr;
  FcResult r;
  FcPattern *m = XftFontMatch (dpy, screen, p, &r);
  FcPatternDestroy (p);
  return m ? XftFontOpenPattern (dpy, m) : nullptr;
}

XftFont *XftFontOpen (Display *dpy, int screen, ...)
{
  va_list va;
  va_start (va, screen);
  FcPattern *p = FcPatternVaBuild (nullptr, va);
  va_end (va);
  if (!p) return nullptr;
  FcResult r;
  FcPattern *m = XftFontMatch (dpy, screen, p, &r);
  FcPatternDestroy (p);
  return m ? XftFontOpenPattern (dpy, m) : nullptr;
}

XftFont *XftFontOpenXlfd (Display *dpy, int, _Xconst char *xlfd)
{
  bool ok = false;
  QFont qf = mq_font_from_xlfd (QString::fromLatin1 (xlfd), &ok);
  if (!ok) return nullptr;
  FcPattern *p = FcPatternCreate ();
  QByteArray fam = qf.family ().toUtf8 ();
  FcPatternAddString (p, FC_FAMILY, (const FcChar8 *) fam.constData ());
  FcPatternAddDouble (p, FC_PIXEL_SIZE, qf.pixelSize () > 0 ? qf.pixelSize () : 12);
  FcResult r;
  FcPattern *m = XftFontMatch (dpy, 0, p, &r);
  FcPatternDestroy (p);
  return m ? XftFontOpenPattern (dpy, m) : nullptr;
}

XftFont *XftFontCopy (Display *, XftFont *pub)
{
  if (pub) F (pub)->refs++;
  return pub;
}

void XftFontClose (Display *, XftFont *pub)
{
  if (!pub) return;
  MqXftFont *f = F (pub);
  if (--f->refs > 0) return;
  if (f->pub.charset) FcCharSetDestroy (f->pub.charset);
  if (f->pub.pattern) FcPatternDestroy (f->pub.pattern);
  delete f;
}

FcBool XftCharExists (Display *, XftFont *pub, FcChar32 ucs4)
{
  if (!pub) return FcFalse;
  if (pub->charset && FcCharSetHasChar (pub->charset, ucs4)) return FcTrue;
  return F (pub)->raw.supportsCharacter ((uint) ucs4);
}

FT_UInt XftCharIndex (Display *, XftFont *pub, FcChar32 ucs4)
{
  if (!pub) return 0;
  QList<quint32> g = F (pub)->raw.glyphIndexesForString (QString::fromUcs4 ((const char32_t *) &ucs4, 1));
  return g.isEmpty () ? 0 : g.first ();
}

/* ---- extents ---------------------------------------------------------- */
void XftTextExtents8 (Display *, XftFont *f, _Xconst FcChar8 *s, int len, XGlyphInfo *gi) { extents (f, latin1 (s, len), gi); }
void XftTextExtents16 (Display *, XftFont *f, _Xconst FcChar16 *s, int len, XGlyphInfo *gi) { extents (f, ucs2 (s, len), gi); }
void XftTextExtents32 (Display *, XftFont *f, _Xconst FcChar32 *s, int len, XGlyphInfo *gi) { extents (f, ucs4 (s, len), gi); }
void XftTextExtentsUtf8 (Display *, XftFont *f, _Xconst FcChar8 *s, int len, XGlyphInfo *gi) { extents (f, utf8 (s, len), gi); }
void XftTextExtentsUtf16 (Display *, XftFont *f, _Xconst FcChar8 *s, FcEndian e, int len, XGlyphInfo *gi) { extents (f, utf16 (s, e, len), gi); }

/* ---- colours ---------------------------------------------------------- */
Bool XftColorAllocValue (Display *dpy, Visual *, Colormap cmap, _Xconst XRenderColor *c, XftColor *result)
{
  XColor xc;
  xc.red = c->red; xc.green = c->green; xc.blue = c->blue;
  xc.flags = DoRed | DoGreen | DoBlue;
  if (!XAllocColor (dpy, cmap, &xc)) return False;
  result->pixel = xc.pixel;
  result->color = *c;
  return True;
}

Bool XftColorAllocName (Display *dpy, _Xconst Visual *v, Colormap cmap, _Xconst char *name, XftColor *result)
{
  XColor exact, screen;
  if (!XAllocNamedColor (dpy, cmap, name, &screen, &exact)) return False;
  result->pixel = screen.pixel;
  result->color.red = exact.red;
  result->color.green = exact.green;
  result->color.blue = exact.blue;
  result->color.alpha = 0xffff;
  (void) v;
  return True;
}

void XftColorFree (Display *dpy, Visual *, Colormap cmap, XftColor *color)
{
  if (color) XFreeColors (dpy, cmap, &color->pixel, 1, 0);
}

/* ---- drawing ---------------------------------------------------------- */
XftDraw *XftDrawCreate (Display *dpy, Drawable drawable, Visual *visual, Colormap colormap)
{
  auto *d = new MqXftDraw { dpy, drawable, visual, colormap };
  return reinterpret_cast<XftDraw *> (d);
}
XftDraw *XftDrawCreateBitmap (Display *dpy, Pixmap bitmap) { return XftDrawCreate (dpy, bitmap, nullptr, None); }
XftDraw *XftDrawCreateAlpha (Display *dpy, Pixmap pixmap, int) { return XftDrawCreate (dpy, pixmap, nullptr, None); }
void XftDrawChange (XftDraw *xd, Drawable drawable) { if (xd) reinterpret_cast<MqXftDraw *> (xd)->drawable = drawable; }
Display *XftDrawDisplay (XftDraw *xd) { return xd ? reinterpret_cast<MqXftDraw *> (xd)->dpy : nullptr; }
Drawable XftDrawDrawable (XftDraw *xd) { return xd ? reinterpret_cast<MqXftDraw *> (xd)->drawable : None; }
Colormap XftDrawColormap (XftDraw *xd) { return xd ? reinterpret_cast<MqXftDraw *> (xd)->colormap : None; }
Visual *XftDrawVisual (XftDraw *xd) { return xd ? reinterpret_cast<MqXftDraw *> (xd)->visual : nullptr; }
void XftDrawDestroy (XftDraw *xd) { delete reinterpret_cast<MqXftDraw *> (xd); }

Bool XftDrawSetClip (XftDraw *xd, Region r)
{
  auto *d = reinterpret_cast<MqXftDraw *> (xd);
  if (!d) return False;
  d->clipped = r != nullptr;
  d->clip = r ? mq_region_qt (r) : QRegion ();
  return True;
}

Bool XftDrawSetClipRectangles (XftDraw *xd, int xo, int yo, _Xconst XRectangle *rects, int n)
{
  auto *d = reinterpret_cast<MqXftDraw *> (xd);
  if (!d) return False;
  QRegion r;
  for (int i = 0; i < n; i++) r += QRect (xo + rects[i].x, yo + rects[i].y, rects[i].width, rects[i].height);
  d->clipped = true;
  d->clip = r;
  return True;
}

/* children are separate surfaces here: drawing never reaches into them */
void XftDrawSetSubwindowMode (XftDraw *, int) {}

void XftDrawRect (XftDraw *xd, _Xconst XftColor *color, int x, int y, unsigned int w, unsigned int h)
{
  auto *d = reinterpret_cast<MqXftDraw *> (xd);
  if (!d) return;
  QImage *img = mq_window_image (d->drawable, true);
  if (!img) return;
  {
    QPainter p (img);
    if (d->clipped) p.setClipRegion (d->clip);
    const XRenderColor &c = color->color;
    p.fillRect (QRect (x, y, (int) w, (int) h), QColor (c.red >> 8, c.green >> 8, c.blue >> 8, c.alpha >> 8));
  }
  mq_window_flush (d->drawable);
}

void XftDrawString8 (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FcChar8 *s, int len) { draw_string (d, c, f, x, y, latin1 (s, len)); }
void XftDrawString16 (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FcChar16 *s, int len) { draw_string (d, c, f, x, y, ucs2 (s, len)); }
void XftDrawString32 (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FcChar32 *s, int len) { draw_string (d, c, f, x, y, ucs4 (s, len)); }
void XftDrawStringUtf8 (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FcChar8 *s, int len) { draw_string (d, c, f, x, y, utf8 (s, len)); }
void XftDrawStringUtf16 (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FcChar8 *s, FcEndian e, int len) { draw_string (d, c, f, x, y, utf16 (s, e, len)); }

/* ---- glyphs ----------------------------------------------------------- */
void XftGlyphExtents (Display *, XftFont *pub, _Xconst FT_UInt *glyphs, int n, XGlyphInfo *gi)
{
  memset (gi, 0, sizeof (*gi));
  if (!pub || n <= 0) return;
  MqXftFont *f = F (pub);
  QList<quint32> ids;
  for (int i = 0; i < n; i++) ids << glyphs[i];
  QList<QPointF> adv = f->raw.advancesForGlyphIndexes (ids);
  QRectF ink;
  int x = 0;
  for (int i = 0; i < n; i++) {
    ink |= f->raw.boundingRect (ids[i]).translated (x, 0);
    x += qRound (adv.value (i).x ());
  }
  QRect r = ink.toAlignedRect ();
  gi->width = (unsigned short) qMax (0, r.width ());
  gi->height = (unsigned short) qMax (0, r.height ());
  gi->x = (short) -r.x ();
  gi->y = (short) -r.y ();
  gi->xOff = (short) x;
}

FcBool XftFontCheckGlyph (Display *, XftFont *, FcBool, FT_UInt, FT_UInt *, int *nmissing)
{
  if (nmissing) *nmissing = 0;
  return FcFalse;   /* glyphs are always there: Qt renders them on demand */
}

void XftDrawGlyphs (XftDraw *d, _Xconst XftColor *c, XftFont *f, int x, int y, _Xconst FT_UInt *glyphs, int n)
{
  draw_placed (d, c, advance_glyphs (f, x, y, glyphs, n));
}

void XftDrawGlyphSpec (XftDraw *d, _Xconst XftColor *c, XftFont *f, _Xconst XftGlyphSpec *g, int n)
{
  QList<Placed> gl;
  for (int i = 0; i < n; i++) gl << Placed { f, (quint32) g[i].glyph, g[i].x, g[i].y };
  draw_placed (d, c, gl);
}

void XftDrawGlyphFontSpec (XftDraw *d, _Xconst XftColor *c, _Xconst XftGlyphFontSpec *g, int n)
{
  QList<Placed> gl;
  for (int i = 0; i < n; i++) gl << Placed { g[i].font, (quint32) g[i].glyph, g[i].x, g[i].y };
  draw_placed (d, c, gl);
}

void XftDrawCharSpec (XftDraw *d, _Xconst XftColor *c, XftFont *f, _Xconst XftCharSpec *ch, int n)
{
  QList<Placed> gl;
  for (int i = 0; i < n; i++) gl << Placed { f, (quint32) XftCharIndex (nullptr, f, ch[i].ucs4), ch[i].x, ch[i].y };
  draw_placed (d, c, gl);
}

void XftDrawCharFontSpec (XftDraw *d, _Xconst XftColor *c, _Xconst XftCharFontSpec *ch, int n)
{
  QList<Placed> gl;
  for (int i = 0; i < n; i++) gl << Placed { ch[i].font, (quint32) XftCharIndex (nullptr, ch[i].font, ch[i].ucs4), ch[i].x, ch[i].y };
  draw_placed (d, c, gl);
}

/* ---- XLFD names as patterns ------------------------------------------- */
FcPattern *XftXlfdParse (_Xconst char *xlfd, Bool ignore_scalable, Bool)
{
  if (!xlfd || xlfd[0] != '-') return nullptr;
  QList<QByteArray> f = QByteArray (xlfd + 1).split ('-');
  if (f.size () < 13) return nullptr;
  auto set = [] (const QByteArray &v) { return !v.isEmpty () && v != "*" && v != "?"; };
  FcPattern *p = FcPatternCreate ();
  if (set (f[0])) FcPatternAddString (p, FC_FOUNDRY, (const FcChar8 *) f[0].constData ());
  if (set (f[1])) FcPatternAddString (p, FC_FAMILY, (const FcChar8 *) f[1].constData ());
  QByteArray w = f[2].toLower ();
  if (set (w)) {
    int fw = FC_WEIGHT_MEDIUM;
    if (w.contains ("thin")) fw = FC_WEIGHT_THIN;
    else if (w.contains ("extralight") || w.contains ("ultralight")) fw = FC_WEIGHT_EXTRALIGHT;
    else if (w.contains ("light")) fw = FC_WEIGHT_LIGHT;
    else if (w.contains ("demi") || w.contains ("semi")) fw = FC_WEIGHT_DEMIBOLD;
    else if (w.contains ("extrabold") || w.contains ("ultrabold")) fw = FC_WEIGHT_EXTRABOLD;
    else if (w.contains ("bold")) fw = FC_WEIGHT_BOLD;
    else if (w.contains ("black") || w.contains ("heavy")) fw = FC_WEIGHT_BLACK;
    FcPatternAddInteger (p, FC_WEIGHT, fw);
  }
  QByteArray sl = f[3].toLower ();
  if (set (sl))
    FcPatternAddInteger (p, FC_SLANT, sl == "i" ? FC_SLANT_ITALIC : sl == "o" ? FC_SLANT_OBLIQUE : FC_SLANT_ROMAN);
  bool okp = false, okt = false;
  int px = f[6].toInt (&okp), pt = f[7].toInt (&okt);
  if (okp && px > 0) FcPatternAddDouble (p, FC_PIXEL_SIZE, px);
  else if (okt && pt > 0) FcPatternAddDouble (p, FC_SIZE, pt / 10.0);
  else if (!ignore_scalable) FcPatternAddBool (p, FC_SCALABLE, FcTrue);
  QByteArray sp = f[10].toLower ();
  if (sp == "m" || sp == "c") FcPatternAddInteger (p, FC_SPACING, sp == "m" ? FC_MONO : FC_CHARCELL);
  else if (sp == "p") FcPatternAddInteger (p, FC_SPACING, FC_PROPORTIONAL);
  return p;
}

} // extern "C"
