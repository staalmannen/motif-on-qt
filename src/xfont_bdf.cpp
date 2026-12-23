/* Bitmap fonts in BDF, the X server's font source format.
 *
 * Some fonts are not text but pictures: OPEN LOOK's glyph font (XView and
 * olgx draw check boxes, menu marks, scroll bar arrows and the window
 * buttons with it) and its cursor font. No outline font stands in for them,
 * so our Xlib reads them as the X server did, from the BDF files they ship
 * as: the same metrics, the same pixels.
 *
 * Fonts are found in MOTIFQT_FONTPATH (directories, ':' between them) and
 * then among the fonts built in (XView's, tools/embed_bdf.cmake). A name
 * matches the FONT line of a file, as an XLFD pattern ('*' and '?', case
 * ignored), or an alias of fonts.alias. */
#include "private.h"
#include "xfont_bdf.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>

namespace {

#include "xfont_bdf_builtin.inc"

/* a font file on disk, or one built in (data) */
struct Entry { QString name, file; const char *data = nullptr; };

QStringList font_dirs ()
{
  QByteArray env = qgetenv ("MOTIFQT_FONTPATH");
  return QString::fromLocal8Bit (env).split (':', Qt::SkipEmptyParts);
}

QIODevice *open_entry (const Entry &e)
{
  QIODevice *d;
  if (e.data) {
    auto *b = new QBuffer;
    b->setData (e.data, (int) strlen (e.data));
    d = b;
  } else d = new QFile (e.file);
  if (!d->open (QIODevice::ReadOnly)) { delete d; return nullptr; }
  return d;
}

/* every font's name (its FONT line), and the aliases */
struct Catalog {
  QList<Entry> fonts;
  QHash<QString, QString> aliases;   /* lower case alias -> font name */
};

void add_font (Catalog *c, Entry e)
{
  QIODevice *d = open_entry (e);
  if (!d) return;
  for (int i = 0; i < 200 && !d->atEnd (); i++) {
    QByteArray l = d->readLine ().trimmed ();
    if (l.startsWith ("FONT ")) { e.name = QString::fromLatin1 (l.mid (5)).trimmed (); c->fonts.append (e); break; }
    if (l.startsWith ("STARTCHAR")) break;
  }
  delete d;
}

void add_aliases (Catalog *c, QIODevice *d)
{
  static const QRegularExpression re ("^\\s*(\\S+)\\s+\"?([^\"]+)\"?\\s*$");
  while (!d->atEnd ()) {
    QString l = QString::fromLatin1 (d->readLine ());
    if (l.startsWith ('!')) continue;
    auto m = re.match (l);
    if (m.hasMatch () && !c->aliases.contains (m.captured (1).toLower ()))
      c->aliases.insert (m.captured (1).toLower (), m.captured (2).trimmed ());
  }
}

const Catalog &catalog ()
{
  static Catalog *c;
  if (c) return *c;
  c = new Catalog;
  for (const QString &d : font_dirs ()) {
    QDir dir (d);
    for (const QString &f : dir.entryList ({ "*.bdf" }, QDir::Files, QDir::Name))
      add_font (c, { QString (), dir.filePath (f) });
    QFile alias (dir.filePath ("fonts.alias"));
    if (alias.open (QIODevice::ReadOnly)) add_aliases (c, &alias);
  }
  for (const auto &b : mq_builtin_bdf) {
    if (!strcmp (b.file, "fonts.alias")) {
      QBuffer buf;
      buf.setData (b.data, (int) strlen (b.data));
      buf.open (QIODevice::ReadOnly);
      add_aliases (c, &buf);
    } else add_font (c, { QString (), QString::fromLatin1 (b.file), b.data });
  }
  return *c;
}

/* an XLFD pattern: '*' any run of characters (across '-'), '?' one, case ignored */
bool xlfd_match (const char *p, const char *s)
{
  for (; *p; p++, s++) {
    if (*p == '*') {
      while (p[1] == '*') p++;
      if (!p[1]) return true;
      for (; *s; s++)
        if (xlfd_match (p + 1, s)) return true;
      return false;
    }
    if (!*s) return false;
    if (*p != '?' && QChar::toLower ((uint) (uchar) *p) != QChar::toLower ((uint) (uchar) *s)) return false;
  }
  return !*s;
}

const Entry *find_entry (const QString &pattern)
{
  const Catalog &c = catalog ();
  QString name = c.aliases.value (pattern.toLower (), pattern);
  QByteArray p = name.toLatin1 ();
  for (const Entry &e : c.fonts)
    if (xlfd_match (p.constData (), e.name.toLatin1 ().constData ())) return &e;
  return nullptr;
}

MqBdfFont *parse (const Entry &e)
{
  QIODevice *dev = open_entry (e);
  if (!dev) return nullptr;
  QIODevice &f = *dev;
  auto *font = new MqBdfFont;
  font->name = e.name;
  MqBdfGlyph g;
  int rows = -1, row = 0;
  bool have_ascent = false, have_descent = false;
  int bbox_h = 0, bbox_y = 0;
  while (!f.atEnd ()) {
    QByteArray l = f.readLine ().trimmed ();
    if (rows >= 0) {
      if (l == "ENDCHAR") {
        if (g.encoding >= 0 && g.encoding < 0x10000) font->glyphs.insert (g.encoding, g);
        rows = -1;
        continue;
      }
      if (row < g.bits.height ()) {
        bool ok;
        /* each row: the bits, left to right, padded to whole bytes */
        for (int x = 0; x < g.bits.width (); x++) {
          int byte = l.mid ((x / 8) * 2, 2).toInt (&ok, 16);
          if (ok && (byte & (0x80 >> (x % 8)))) g.bits.setPixel (x, row, 1);
        }
      }
      row++;
      continue;
    }
    QList<QByteArray> w = l.split (' ');
    w.removeAll (QByteArray ());
    if (w.isEmpty ()) continue;
    const QByteArray &k = w[0];
    if (k == "STARTCHAR") g = MqBdfGlyph ();
    else if (k == "ENCODING" && w.size () > 1) g.encoding = w[1].toInt ();
    else if (k == "DWIDTH" && w.size () > 1) g.width = (short) w[1].toInt ();
    else if (k == "BBX" && w.size () > 4) {
      g.w = w[1].toInt (); g.h = w[2].toInt (); g.xoff = w[3].toInt (); g.yoff = w[4].toInt ();
    } else if (k == "BITMAP") {
      g.bits = QImage (qMax (1, g.w), qMax (1, g.h), QImage::Format_Mono);
      g.bits.setColor (0, 0); g.bits.setColor (1, 1);
      g.bits.fill (0);
      rows = g.h; row = 0;
    } else if (k == "FONT_ASCENT" && w.size () > 1) { font->ascent = w[1].toInt (); have_ascent = true; }
    else if (k == "FONT_DESCENT" && w.size () > 1) { font->descent = w[1].toInt (); have_descent = true; }
    else if (k == "DEFAULT_CHAR" && w.size () > 1) font->default_char = w[1].toInt ();
    else if (k == "FONTBOUNDINGBOX" && w.size () > 4) { bbox_h = w[2].toInt (); bbox_y = w[4].toInt (); }
  }
  /* without the properties: the font's bounding box (as bdftopcf does) */
  if (!have_ascent) font->ascent = bbox_h + bbox_y;
  if (!have_descent) font->descent = -bbox_y;
  delete dev;
  return font;
}

}

MqBdfFont *mq_bdf_open (const QString &name)
{
  static QHash<QString, MqBdfFont *> loaded;   /* by file: fonts stay loaded */
  const Entry *e = find_entry (name.trimmed ());
  if (!e) return nullptr;
  auto it = loaded.constFind (e->file);
  if (it != loaded.constEnd ()) return it.value ();
  MqBdfFont *f = parse (*e);
  loaded.insert (e->file, f);
  return f;
}

QStringList mq_bdf_list (const QString &pattern)
{
  QStringList out;
  const Catalog &c = catalog ();
  QByteArray p = pattern.toLatin1 ();
  for (const Entry &e : c.fonts)
    if (xlfd_match (p.constData (), e.name.toLatin1 ().constData ())) out << e.name;
  for (auto it = c.aliases.constBegin (); it != c.aliases.constEnd (); ++it)
    if (xlfd_match (p.constData (), it.key ().toLatin1 ().constData ()) && find_entry (it.value ())) out << it.key ();
  return out;
}

const MqBdfGlyph *mq_bdf_glyph (const MqBdfFont *f, int c)
{
  auto it = f->glyphs.constFind (c);
  if (it != f->glyphs.constEnd ()) return &it.value ();
  it = f->glyphs.constFind (f->default_char);   /* X draws the default character for a missing one */
  return it != f->glyphs.constEnd () ? &it.value () : nullptr;
}

int mq_bdf_text_width (const MqBdfFont *f, const uint *s, int n)
{
  int w = 0;
  for (int i = 0; i < n; i++)
    if (const MqBdfGlyph *g = mq_bdf_glyph (f, (int) s[i])) w += g->width;
  return w;
}

void mq_bdf_extents (const MqBdfFont *f, const uint *s, int n, XCharStruct *out)
{
  memset (out, 0, sizeof *out);
  int x = 0;
  bool first = true;
  for (int i = 0; i < n; i++) {
    const MqBdfGlyph *g = mq_bdf_glyph (f, (int) s[i]);
    if (!g) continue;
    short lb = (short) (x + g->xoff), rb = (short) (x + g->xoff + g->w);
    short as = (short) (g->h + g->yoff), de = (short) -g->yoff;
    if (first) { out->lbearing = lb; out->rbearing = rb; out->ascent = as; out->descent = de; first = false; }
    else {
      out->lbearing = qMin (out->lbearing, lb); out->rbearing = qMax (out->rbearing, rb);
      out->ascent = qMax (out->ascent, as); out->descent = qMax (out->descent, de);
    }
    x += g->width;
  }
  out->width = (short) x;
}

void mq_bdf_fill_struct (const MqBdfFont *f, XFontStruct *fs)
{
  int lo = 0xffff, hi = 0;
  for (auto it = f->glyphs.constBegin (); it != f->glyphs.constEnd (); ++it) {
    lo = qMin (lo, it.key ());
    hi = qMax (hi, it.key ());
  }
  if (lo > hi) lo = hi = 0;
  fs->direction = FontLeftToRight;
  /* one row of up to 256 characters, or rows (byte1) of them: X's layout */
  if (hi < 256) {
    fs->min_byte1 = fs->max_byte1 = 0;
    fs->min_char_or_byte2 = lo; fs->max_char_or_byte2 = hi;
  } else {
    fs->min_byte1 = lo >> 8; fs->max_byte1 = hi >> 8;
    fs->min_char_or_byte2 = 0; fs->max_char_or_byte2 = 255;
  }
  fs->default_char = f->default_char >= 0 ? f->default_char : 0;
  fs->ascent = f->ascent;
  fs->descent = f->descent;
  int cols = fs->max_char_or_byte2 - fs->min_char_or_byte2 + 1;
  int n = cols * (fs->max_byte1 - fs->min_byte1 + 1);
  fs->per_char = (XCharStruct *) calloc (n, sizeof (XCharStruct));
  bool first = true, all = true;
  for (int i = 0; i < n; i++) {
    int c = ((fs->min_byte1 + i / cols) << 8) | (fs->min_char_or_byte2 + i % cols);
    auto it = f->glyphs.constFind (c);
    if (it == f->glyphs.constEnd ()) { all = false; continue; }   /* all zero: no such character */
    const MqBdfGlyph &g = it.value ();
    XCharStruct &cs = fs->per_char[i];
    cs.width = g.width;
    cs.lbearing = (short) g.xoff;
    cs.rbearing = (short) (g.xoff + g.w);
    cs.ascent = (short) (g.h + g.yoff);
    cs.descent = (short) -g.yoff;
    if (first) { fs->min_bounds = fs->max_bounds = cs; first = false; continue; }
    XCharStruct &mn = fs->min_bounds, &mx = fs->max_bounds;
    mn.width = qMin (mn.width, cs.width); mx.width = qMax (mx.width, cs.width);
    mn.lbearing = qMin (mn.lbearing, cs.lbearing); mx.lbearing = qMax (mx.lbearing, cs.lbearing);
    mn.rbearing = qMin (mn.rbearing, cs.rbearing); mx.rbearing = qMax (mx.rbearing, cs.rbearing);
    mn.ascent = qMin (mn.ascent, cs.ascent); mx.ascent = qMax (mx.ascent, cs.ascent);
    mn.descent = qMin (mn.descent, cs.descent); mx.descent = qMax (mx.descent, cs.descent);
  }
  fs->all_chars_exist = all;
}

QImage mq_bdf_render (const MqBdfFont *f, const uint *s, int n, QRgb fg, QPoint *origin)
{
  XCharStruct ext;
  mq_bdf_extents (f, s, n, &ext);
  int w = ext.rbearing - ext.lbearing, h = ext.ascent + ext.descent;
  *origin = QPoint (ext.lbearing, -ext.ascent);
  if (w <= 0 || h <= 0) return QImage ();
  QImage img (w, h, QImage::Format_ARGB32_Premultiplied);
  img.fill (0);
  int x = 0;
  for (int i = 0; i < n; i++) {
    const MqBdfGlyph *g = mq_bdf_glyph (f, (int) s[i]);
    if (!g) continue;
    int gx = x + g->xoff - ext.lbearing, gy = ext.ascent - (g->h + g->yoff);
    for (int r = 0; r < g->h; r++)
      for (int c = 0; c < g->w; c++)
        if (g->bits.pixelIndex (c, r)) {
          int px = gx + c, py = gy + r;
          if (px >= 0 && py >= 0 && px < w && py < h) img.setPixel (px, py, fg | 0xff000000);
        }
    x += g->width;
  }
  return img;
}
