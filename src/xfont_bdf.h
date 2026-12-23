/* Bitmap (BDF) fonts for our Xlib: xfont_bdf.cpp */
#pragma once
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QString>
#include <QStringList>

struct MqBdfGlyph {
  int encoding = -1;
  short width = 0;                 /* advance (DWIDTH) */
  int w = 0, h = 0, xoff = 0, yoff = 0;   /* bounding box (BBX), yoff up from the baseline */
  QImage bits;                     /* Format_Mono, index 1 = ink */
};

struct MqBdfFont {
  QString name;
  int ascent = 0, descent = 0, default_char = -1;
  QHash<int, MqBdfGlyph> glyphs;
};

/* a loaded font for an XLFD name or pattern, or an alias; null: none */
MqBdfFont *mq_bdf_open (const QString &name);
QStringList mq_bdf_list (const QString &pattern);
const MqBdfGlyph *mq_bdf_glyph (const MqBdfFont *f, int c);
int mq_bdf_text_width (const MqBdfFont *f, const uint *s, int n);
void mq_bdf_extents (const MqBdfFont *f, const uint *s, int n, XCharStruct *out);
void mq_bdf_fill_struct (const MqBdfFont *f, XFontStruct *fs);
/* the string's ink in fg; origin: its top-left from the drawing origin */
QImage mq_bdf_render (const MqBdfFont *f, const uint *s, int n, QRgb fg, QPoint *origin);
