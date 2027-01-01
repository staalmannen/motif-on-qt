/*
 * Motif on Qt - the part of Xlib Motif programs use, without an X server.
 *
 * A Display is a single fake connection. Windows and pixmaps are ids in a
 * registry: a widget's window draws into a backing QImage that its QWidget
 * paints; pixmaps are QImages. GCs hold X graphics state and drawing calls
 * become QPainter operations with X's pixel conventions (no antialiasing,
 * outlines one pixel larger than the rectangle, arcs in 1/64 degrees).
 * Licensed under the LGPL 2.1 or later; see LICENSE.LGPL.
 */
#include "private.h"
#include <QDateTime>
#include <QtGui/qtguiglobal.h>
#if QT_CONFIG(opengl)
#include <QOpenGLContext>
#endif
#include <X11/XKBlib.h>

#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/extensions/shape.h>

#include <QScreen>
#include <QPainterPath>
#include <QFontDatabase>
#include <cstring>
#include <cstdarg>
#include <clocale>
#include <langinfo.h>
#include <strings.h>
#include <QStringDecoder>
#include <QStringEncoder>
#include <cstdlib>
#include <type_traits>
#include <dlfcn.h>
#include <link.h>
#include "xfont_bdf.h"

/* ======================================================================
 * Display, screen, visual
 * ====================================================================== */
typedef std::remove_pointer_t<_XPrivDisplay> PrivDisplay;
Display *mq_display = nullptr;
static Screen s_screen;
static Visual s_visual;
static Depth s_depths[2];
static GC s_default_gc;
Screen *mq_screen_ptr = &s_screen;

static void *real_dlopen (const char *file, int mode)
{
  static auto real = (void *(*) (const char *, int)) dlsym (RTLD_NEXT, "dlopen");
  return real ? real (file, mode) : nullptr;
}

void *mq_real_symbol (const char *name)
{
  void *p = dlsym (RTLD_NEXT, name);
  if (!p) {
    /* not loaded: open the system libX11 privately */
    static void *x11 = real_dlopen ("libX11.so.6", RTLD_LAZY | RTLD_LOCAL | RTLD_NOLOAD);
    if (x11) p = dlsym (x11, name);
  }
  return p;
}

/* Is code at this address in an object that does not use this library
 * (Qt, libGL ...)? Programs and libraries built against Motif on Qt name
 * libmotif-on-qt in their DT_NEEDED entries. dl_iterate_phdr (glibc and
 * musl) finds the object holding the address and its dynamic section. */
namespace {
struct CallerQuery {
  uintptr_t addr;
  uintptr_t self;            /* an address in this library */
  int result = -1;           /* -1 not found, 0 ours, 1 foreign */
};

bool object_contains (const dl_phdr_info *info, uintptr_t addr)
{
  for (int i = 0; i < info->dlpi_phnum; i++) {
    const ElfW(Phdr) &ph = info->dlpi_phdr[i];
    if (ph.p_type != PT_LOAD) continue;
    uintptr_t lo = info->dlpi_addr + ph.p_vaddr;
    if (addr >= lo && addr < lo + ph.p_memsz) return true;
  }
  return false;
}

int find_caller (dl_phdr_info *info, size_t, void *data)
{
  auto *q = static_cast<CallerQuery *> (data);
  if (!object_contains (info, q->addr)) return 0;
  if (object_contains (info, q->self)) { q->result = 0; return 1; }
  const ElfW(Dyn) *dyn = nullptr;
  for (int i = 0; i < info->dlpi_phnum; i++)
    if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
      dyn = reinterpret_cast<const ElfW(Dyn) *> (info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
  q->result = 0;
  if (!dyn) return 1;
  uintptr_t strtab = 0;
  for (const ElfW(Dyn) *d = dyn; d->d_tag != DT_NULL; d++)
    if (d->d_tag == DT_STRTAB) strtab = d->d_un.d_ptr;
  if (!strtab) return 1;
  /* glibc relocates the dynamic section's pointers, musl does not */
  if (strtab < info->dlpi_addr) strtab += info->dlpi_addr;
  q->result = 1;
  for (const ElfW(Dyn) *d = dyn; d->d_tag != DT_NULL; d++)
    if (d->d_tag == DT_NEEDED && strstr (reinterpret_cast<const char *> (strtab) + d->d_un.d_val, "libmotif-on-qt")) {
      q->result = 0;
      break;
    }
  return 1;
}
}

static bool foreign_caller (void *addr)
{
  CallerQuery q { reinterpret_cast<uintptr_t> (addr), reinterpret_cast<uintptr_t> (&find_caller) };
  dl_iterate_phdr (find_caller, &q);
  return q.result == 1;
}

/* Programs that load X client libraries at run time (FLTK 1.3 opens
 * libXrandr whenever dlopen exists, and its file chooser GTK) would hand
 * them our Display, which is no X connection: the system's libXrandr
 * crashes in libX11's _XFlush. For the program and libraries built on Motif
 * on Qt those libraries are not there, as on a system without them; Qt and
 * the other foreign objects get the real dlopen. */
static bool x_client_library (const char *file)
{
  const char *base = strrchr (file, '/');
  base = base ? base + 1 : file;
  static const char *const names[] = {
    "libX11.so", "libX11-xcb.so", "libXext.so", "libXrandr.so", "libXinerama.so", "libXft.so", "libXrender.so",
    "libXcursor.so", "libXfixes.so", "libXi.so", "libXdbe.so", "libXss.so", "libXxf86vm.so", "libXcomposite.so",
    "libXdamage.so", "libXmu.so", "libXt.so", "libXm.so", "libgtk-x11-2.0.so", "libgdk-x11-2.0.so", "libgtk-3.so",
    "libgdk-3.so", "libgtk-4.so" };
  for (const char *n : names)
    if (!strncmp (base, n, strlen (n))) return true;
  return false;
}
/* glibc declares dlopen with __THROWNL (noexcept), musl with nothing */
#ifndef __THROWNL
#define __THROWNL
#endif
extern "C" void *dlopen (const char *file, int mode) __THROWNL
{
  if (file && !(mode & RTLD_NOLOAD) && x_client_library (file) && !foreign_caller (__builtin_return_address (0)))
    return nullptr;
  return real_dlopen (file, mode);
}

struct _XGC {
  XGCValues v;
  QVector<qreal> dashes;
  QList<QRect> clip_rects;
  bool has_clip_rects = false;
};

enum { ROOT_WINDOW = 1, DEFAULT_COLORMAP = 2 };

static XID s_next_id = 0x100;
static XID alloc_id () { return s_next_id++; }

void mq_xlib_init ()
{
  if (mq_display) return;
  /* room for the whole struct _XDisplay of X11/Xlibint.h, zeroed: code
   * built against Xlibint (Xmu, programs) may read its later fields */
  auto *d = (PrivDisplay *) calloc (1, 8192);   /* sizeof (struct _XDisplay): 4720 on x86_64 */
  d->fd = mq_connection_fd ();   /* ConnectionNumber reads it (xconn.cpp) */
  d->proto_major_version = 11;
  d->proto_minor_version = 0;
  d->vendor = (char *) "Motif on Qt";
  d->release = 1;
  d->byte_order = LSBFirst;
  d->bitmap_unit = 32;
  d->bitmap_pad = 32;
  d->bitmap_bit_order = LSBFirst;
  d->display_name = (char *) ":qt";
  d->default_screen = 0;
  d->nscreens = 1;
  d->screens = &s_screen;
  d->min_keycode = 8;
  d->max_keycode = 255;
  mq_display = (Display *) d;

  s_visual.visualid = 0x21;
  s_visual.c_class = TrueColor;
  s_visual.red_mask = 0xff0000;
  s_visual.green_mask = 0x00ff00;
  s_visual.blue_mask = 0x0000ff;
  s_visual.bits_per_rgb = 8;
  s_visual.map_entries = 256;
  s_depths[0].depth = 24;
  s_depths[0].nvisuals = 1;
  s_depths[0].visuals = &s_visual;
  s_depths[1].depth = 1;

  QRect geo = QGuiApplication::primaryScreen () ? QGuiApplication::primaryScreen ()->geometry () : QRect (0, 0, 1280, 1024);
  s_screen.display = mq_display;
  s_screen.root = ROOT_WINDOW;
  s_screen.width = geo.width ();
  s_screen.height = geo.height ();
  s_screen.mwidth = geo.width () * 254 / 960;
  s_screen.mheight = geo.height () * 254 / 960;
  s_screen.ndepths = 2;
  s_screen.depths = s_depths;
  s_screen.root_depth = 24;
  s_screen.root_visual = &s_visual;
  s_screen.cmap = DEFAULT_COLORMAP;
  s_screen.white_pixel = 0xffffff;
  s_screen.black_pixel = 0x000000;
  s_screen.max_maps = s_screen.min_maps = 1;
  s_screen.backing_store = WhenMapped;
  s_screen.save_unders = False;
  s_default_gc = new _XGC;
  memset (&s_default_gc->v, 0, sizeof (XGCValues));
  s_default_gc->v.function = GXcopy;
  s_default_gc->v.foreground = 0;
  s_default_gc->v.background = 0xffffff;
  s_default_gc->v.line_width = 0;
  s_default_gc->v.plane_mask = ~0UL;
  s_default_gc->v.graphics_exposures = True;
  s_default_gc->v.arc_mode = ArcPieSlice;
  s_default_gc->v.cap_style = CapButt;
  s_default_gc->v.dashes = 4;
  s_screen.default_gc = s_default_gc;
}

/* ======================================================================
 * Window / pixmap registry
 * ====================================================================== */
class MqCanvas;

/* a window property as the server keeps it: its type, its format (8, 16
 * or 32) and its items, 32-bit ones stored as longs as clients see them */
struct XProp { Atom type = None; int format = 8; QByteArray data; };

struct DrawableRec {
  Widget widget = nullptr;       /* windows that belong to widgets */
  QPointer<QWidget> qw;          /* windows created with XCreateWindow */
  QImage image;                  /* backing store / pixmap contents */
  int depth = 24;
  bool pixmap = false;
  unsigned long background = 0xd9d9d9;
  QHash<Atom, XProp> props;
  XWMHints wm_hints {};          /* as set with XSetWMHints (flags 0: none) */
  XSizeHints normal_hints {};    /* as set with XSetWMNormalHints */
  QHash<Atom, XSizeHints> size_hints;   /* XSetWMSizeHints for other properties (WM_ZOOM_HINTS) */
  long event_mask = 0;           /* XSelectInput (windows a program created) */
  bool delete_protocol = false;  /* WM_DELETE_WINDOW in XSetWMProtocols */
  bool take_focus_protocol = false;  /* WM_TAKE_FOCUS (XView: the client moves the focus) */
  int border_width = 0;          /* X window border (child windows: drawn by the parent) */
  unsigned long border_pixel = 0;
};

static QHash<XID, DrawableRec> &drawables ()
{
  static QHash<XID, DrawableRec> &h = *new QHash<XID, DrawableRec>;   /* outlives the program's static objects */
  return h;
}

bool mq_foreign_places_children (Widget parent);

/* A child window's border is outside it, as in X: the window (its
 * QWidget) sits border_width in from the position programs give and get,
 * and the parent paints the border round it. Top-level windows have the
 * window manager's frame instead. */
static int border_of (Window w)
{
  auto it = drawables ().constFind (w);
  if (it == drawables ().constEnd () || !it->qw || it->qw->isWindow ()) return 0;
  return it->border_width;
}

Window mq_window_for (Widget w)
{
  if (!w) return 0;
  /* gadgets drawn by a program's own composite use the parent's window */
  if ((R (w)->klass->kind & K_GADGET) && R (w)->parent && mq_foreign_places_children (R (w)->parent)) w = R (w)->parent;
  if (!R (w)->window) {
    while (w && !mq_qw (w) && R (w)->parent) w = R (w)->parent;   /* gadgets use their parent's window */
    if (!w) return 0;
    if (R (w)->window) return R (w)->window;
    R (w)->window = alloc_id ();
    DrawableRec &r = drawables ()[R (w)->window];
    r.widget = w;
    r.qw = mq_qw (w);
  }
  return R (w)->window;
}

Widget mq_widget_for_window (Window win)
{
  auto it = drawables ().constFind (win);
  return it != drawables ().constEnd () ? it.value ().widget : nullptr;
}

unsigned long mq_pixel (const QColor &c) { return ((unsigned long) c.red () << 16) | (c.green () << 8) | c.blue (); }
QColor mq_color (unsigned long p) { return QColor ((p >> 16) & 0xff, (p >> 8) & 0xff, p & 0xff); }

static QWidget *window_widget (Window win)
{
  auto it = drawables ().find (win);
  if (it == drawables ().end ()) return nullptr;
  if (it->widget) return mq_qw (it->widget);
  return it->qw.data ();
}

QWidget *mq_window_qwidget (Window win) { return window_widget (win); }
extern "C" void mq_window_child_focus (QWidget *top, bool in);

/* the windows programs created, shown ones only (for the test script's
 * look-ups in XView's panels) */
extern "C" int mq_xwindow_list (unsigned long *out, int max)
{
  int n = 0;
  for (auto it = drawables ().constBegin (); it != drawables ().constEnd () && n < max; ++it)
    if (it->qw && it->qw->isVisible () && !it->widget) out[n++] = it.key ();
  return n;
}

/* HiDPI: a window's backing image has the widget's device pixel ratio, so
 * what programs draw with Xlib is sharp; programs still see X pixels (the
 * logical size). Pixmaps stay 1:1: programs read and write their pixels */
static qreal window_dpr (QWidget *qw)
{
  qreal d = qw ? qw->devicePixelRatioF () : qApp->devicePixelRatio ();
  return d > 0 ? d : 1;
}

static QImage new_window_image (QSize logical, qreal dpr, const QColor &bg)
{
  QImage img (dpr == 1 ? logical : (QSizeF (logical) * dpr).toSize (), QImage::Format_RGB32);
  img.setDevicePixelRatio (dpr);
  img.fill (bg);
  return img;
}

/* a part of an image in logical (X) pixels, as a 1:1 image */
static QImage logical_copy (const QImage &img, int x, int y, int w, int h)
{
  qreal d = img.devicePixelRatio ();
  if (d == 1) return img.copy (x, y, w, h);
  QImage part = img.copy (QRectF (x * d, y * d, w * d, h * d).toRect ());
  part.setDevicePixelRatio (1);
  return part.scaled (w, h, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

/* a part of an image at its own resolution (drawn back, QPainter scales) */
static QImage device_copy (const QImage &img, int x, int y, int w, int h)
{
  qreal d = img.devicePixelRatio ();
  if (d == 1) return img.copy (x, y, w, h);
  QImage part = img.copy (QRectF (x * d, y * d, w * d, h * d).toRect ());
  part.setDevicePixelRatio (d);
  return part;
}

/* a window's background: its widget's, or the pixel a program gave */
static QColor window_background (const DrawableRec &r, QWidget *qw)
{
  if (r.widget && mq_isset (r.widget, XmNbackground)) return mq_color (mq_get (r.widget, XmNbackground));
  if (!r.widget && r.qw) return QColor::fromRgb ((QRgb) (r.background & 0xffffff));
  return qw ? qw->palette ().color (QPalette::Window) : QColor (0xd9, 0xd9, 0xd9);
}

QImage *mq_window_image (Window win, bool create)
{
  auto it = drawables ().find (win);
  if (it == drawables ().end ()) return nullptr;
  DrawableRec &r = it.value ();
  if (r.pixmap) return &r.image;
  QWidget *qw = window_widget (win);
  QSize want = qw ? qw->size ().expandedTo (QSize (1, 1)) : QSize (1, 1);
  if (r.widget && mq_isset (r.widget, XmNwidth) && !qw->isVisible ())
    want = QSize (qMax (1, mq_geti (r.widget, XmNwidth)), qMax (1, mq_geti (r.widget, XmNheight)));
  if (r.image.isNull () && create) {
    r.image = new_window_image (want, window_dpr (qw), window_background (r, qw));
  }
  return r.image.isNull () ? nullptr : &r.image;
}

void mq_window_resize (Window win, int w, int h)
{
  auto it = drawables ().find (win);
  if (it == drawables ().end () || it->pixmap) return;
  QImage old = it->image;
  QWidget *qw = window_widget (win);
  QImage img = new_window_image (QSize (qMax (1, w), qMax (1, h)), window_dpr (qw), window_background (it.value (), qw));
  if (!old.isNull ()) { QPainter p (&img); p.drawImage (0, 0, old); }   /* NorthWest bit gravity */
  it->image = img;
}

void mq_window_flush (Window win)
{
  if (QWidget *qw = window_widget (win)) qw->update ();
}

static QImage *target (Drawable d)
{
  QImage *img = mq_window_image (d, true);
  return img;
}

QPixmap mq_pixmap_qt (Pixmap p)
{
  auto it = drawables ().constFind (p);
  if (it == drawables ().constEnd () || !it->pixmap) return QPixmap ();
  return QPixmap::fromImage (it->image);
}

static Pixmap new_pixmap (const QImage &img, int depth)
{
  Pixmap id = alloc_id ();
  DrawableRec &r = drawables ()[id];
  r.pixmap = true;
  r.image = img;
  r.depth = depth;
  return id;
}

Pixmap mq_pixmap_from_image (const QImage &img) { return new_pixmap (img.convertToFormat (QImage::Format_ARGB32), 24); }
/* a depth-1 pixmap: white pixels are 1 */
Pixmap mq_bitmap_from_image (const QImage &img) { return new_pixmap (img.convertToFormat (QImage::Format_RGB32), 1); }

/* the 1 bits of a depth-1 pixmap (stored white on black) as a QBitmap
 * whose color1 pixels they are - for clip masks, stipples and shapes.
 * (createMaskFromColor gives white index 1 and QBitmap::fromImage maps
 * white to color0: that inverted every mask.) */
static QBitmap mq_set_bits (const QImage &img)
{
  QImage m (img.size (), QImage::Format_MonoLSB);
  m.setColor (0, QColor (Qt::color0).rgb ());   /* white */
  m.setColor (1, QColor (Qt::color1).rgb ());   /* black */
  m.fill (0);
  for (int y = 0; y < img.height (); y++)
    for (int x = 0; x < img.width (); x++)
      if ((img.pixel (x, y) & 0xffffff) != 0) m.setPixel (x, y, 1);
  return QBitmap::fromImage (m);
}

/* ======================================================================
 * Painting with a GC
 * ====================================================================== */
static QColor gc_color (unsigned long pixel, int depth)
{
  if (depth == 1) return (pixel & 1) ? QColor (Qt::white) : QColor (Qt::black);
  return mq_color (pixel);
}

class GcPainter {
public:
  QPainter p;
  bool ok = false;
  Drawable d;
  /* fill: shapes filled with the GC's fill; else lines, or text */
  GcPainter (Drawable dr, GC gc, bool fill, bool text = false) : d (dr)
  {
    QImage *img = target (dr);
    if (!img || !gc) return;
    ok = p.begin (img);
    if (!ok) return;
    int depth = drawables ().value (dr).depth;
    p.setRenderHint (QPainter::Antialiasing, false);
    QColor fg = gc_color (gc->v.foreground, depth);
    switch (gc->v.function) {
    case GXxor: p.setCompositionMode (QPainter::RasterOp_SourceXorDestination); break;
    case GXinvert: p.setCompositionMode (QPainter::RasterOp_NotDestination); break;
    case GXand: p.setCompositionMode (QPainter::RasterOp_SourceAndDestination); break;
    case GXor: p.setCompositionMode (QPainter::RasterOp_SourceOrDestination); break;
    case GXclear: fg = Qt::black; break;
    case GXset: fg = Qt::white; break;
    default: break;
    }
    QPen pen (fg);
    pen.setWidth (gc->v.line_width);
    /* X's thin lines (width 0) are one pixel wide: one device pixel at 1:1,
     * one X pixel (several device pixels) on HiDPI */
    if (gc->v.line_width == 0 && img->devicePixelRatio () != 1) pen.setWidth (1);
    else pen.setCosmetic (gc->v.line_width == 0);
    pen.setCapStyle (gc->v.cap_style == CapRound ? Qt::RoundCap : gc->v.cap_style == CapProjecting ? Qt::SquareCap : Qt::FlatCap);
    pen.setJoinStyle (gc->v.join_style == JoinRound ? Qt::RoundJoin : gc->v.join_style == JoinBevel ? Qt::BevelJoin : Qt::MiterJoin);
    if (gc->v.line_style != LineSolid) {
      QVector<qreal> pattern = gc->dashes;
      if (pattern.isEmpty ()) pattern = { 4, 4 };
      qreal w = qMax (1, gc->v.line_width);
      for (qreal &x : pattern) x /= w;
      pen.setDashPattern (pattern);
    }
    p.setPen (fill ? QPen (Qt::NoPen) : pen);
    QBrush brush (fg);
    if ((gc->v.fill_style == FillTiled) && gc->v.tile) brush.setTextureImage (drawables ().value (gc->v.tile).image);
    else if ((gc->v.fill_style == FillStippled || gc->v.fill_style == FillOpaqueStippled) && gc->v.stipple) {
      QImage st = drawables ().value (gc->v.stipple).image;
      brush = QBrush (fg, mq_set_bits (st));
    }
    p.setBrush (fill ? brush : QBrush (Qt::NoBrush));
    if (gc->has_clip_rects && !gc->clip_rects.isEmpty ()) {
      QRegion r;
      for (const QRect &cr : gc->clip_rects) r += cr.translated (gc->v.clip_x_origin, gc->v.clip_y_origin);
      p.setClipRegion (r);
    } else if (gc->v.clip_mask && gc->v.clip_mask != None) {
      QImage m = drawables ().value (gc->v.clip_mask).image;
      if (!m.isNull ()) {
        p.setClipRegion (QRegion (mq_set_bits (m)).translated (gc->v.clip_x_origin, gc->v.clip_y_origin));
      }
    }
    /* HiDPI: a line of odd width (thin lines are 1) covers the pixels from
     * x to x + 1 in X, not x - 1/2 to x + 1/2 (Qt) - otherwise a program
     * that erases it by clearing its pixels leaves a sliver */
    if (!fill && !text && img->devicePixelRatio () != 1 && (qMax (1, (int) gc->v.line_width) % 2)) p.translate (0.5, 0.5);
  }
  ~GcPainter ()
  {
    if (ok) p.end ();
    mq_window_flush (d);
  }
};


/* XmStringDraw: lines of text in a box starting at (x, y) = top-left */
void mq_draw_text_lines (Drawable d, GC gc, const QFont &f, int x, int y, int width, int align,
                         const QStringList &lines, bool image, int ul_line, int ul_from, int ul_len)
{
  GcPainter g (d, gc, false, true);
  if (!g.ok) return;
  g.p.setFont (f);
  QFontMetrics fm (f);
  int ly = y;
  for (int i = 0; i < lines.size (); i++) {
    const QString &t = lines[i];
    int tw = fm.horizontalAdvance (t);
    int tx = x;
    if (align == XmALIGNMENT_CENTER) tx = x + (width - tw) / 2;
    else if (align == XmALIGNMENT_END) tx = x + width - tw;
    if (image) g.p.fillRect (tx, ly, tw, fm.height (), gc_color (gc->v.background, drawables ().value (d).depth));
    g.p.drawText (tx, ly + fm.ascent (), t);
    if (i == ul_line) {
      int ux = tx + fm.horizontalAdvance (t.left (ul_from));
      int uw = fm.horizontalAdvance (t.mid (ul_from, ul_len));
      g.p.drawLine (ux, ly + fm.ascent () + 1, ux + uw - 1, ly + fm.ascent () + 1);
    }
    ly += fm.height ();
  }
}

/* ======================================================================
 * Colours
 * ====================================================================== */
static bool parse_color (const char *spec, QColor *out)
{
  if (!spec) return false;
  QString s = QString::fromLatin1 (spec).trimmed ();
  if (s.startsWith ("rgb:", Qt::CaseInsensitive)) {
    QStringList parts = s.mid (4).split ('/');
    if (parts.size () != 3) return false;
    auto comp = [] (const QString &h) { bool ok; uint v = h.toUInt (&ok, 16); uint max = (1u << (4 * h.size ())) - 1; return ok ? v * 255 / max : 0; };
    *out = QColor (comp (parts[0]), comp (parts[1]), comp (parts[2]));
    return true;
  }
  if (s.startsWith ('#')) {
    QString h = s.mid (1);
    int n = h.size () / 3;
    if (n < 1 || n > 4 || h.size () % 3) return false;
    auto comp = [n] (const QString &x) { bool ok; uint v = x.toUInt (&ok, 16); uint max = (1u << (4 * n)) - 1; return v * 255 / max; };
    *out = QColor (comp (h.mid (0, n)), comp (h.mid (n, n)), comp (h.mid (2 * n, n)));
    return true;
  }
  QString name = s.toLower ().remove (' ');
  static const QRegularExpression grey ("^gr[ae]y(\\d+)$");
  auto m = grey.match (name);
  if (m.hasMatch ()) { int v = m.captured (1).toInt () * 255 / 100; *out = QColor (v, v, v); return true; }
  static const QRegularExpression numbered ("^([a-z]+)([1-4])$");   /* X11 "red3" style shades */
  m = numbered.match (name);
  if (m.hasMatch ()) {
    QColor base = QColor::fromString (m.captured (1));
    if (base.isValid ()) {
      static const int factor[] = { 100, 93, 80, 55 };
      int f = factor[m.captured (2).toInt () - 1];
      *out = QColor (base.red () * f / 100, base.green () * f / 100, base.blue () * f / 100);
      return true;
    }
  }
  if (name == "navyblue") name = "navy";
  QColor c = QColor::fromString (name);
  if (!c.isValid ()) return false;
  *out = c;
  return true;
}

/* ======================================================================
 * Fonts
 * ====================================================================== */
static QHash<Font, QFont> &fonts ()
{
  static QHash<Font, QFont> &h = *new QHash<Font, QFont>;   /* outlives the program's static objects */
  return h;
}

/* fonts loaded from BDF files (xfont_bdf.cpp): drawn and measured from
 * their bitmaps; fonts () holds a stand-in of their size for Qt text */
static QHash<Font, MqBdfFont *> &bdf_fonts ()
{
  static QHash<Font, MqBdfFont *> &h = *new QHash<Font, MqBdfFont *>;   /* outlives the program's static objects */
  return h;
}

static MqBdfFont *bdf_for (Font fid) { return fid ? bdf_fonts ().value (fid) : nullptr; }

static QVector<uint> char_codes (const QString &t)
{
  QVector<uint> v (t.size ());
  for (int i = 0; i < t.size (); i++) v[i] = t[i].unicode ();
  return v;
}

/* cursors made from glyphs and pixmaps: ids from alloc_id (); the others
 * are 1 + a Qt cursor shape */
static QHash<Cursor, QCursor> &custom_cursors ()
{
  /* never destroyed: QCursors outlive Qt otherwise (exit-time crash) */
  static QHash<Cursor, QCursor> &h = *new QHash<Cursor, QCursor>;
  return h;
}

static QCursor cursor_for (Cursor c)
{
  auto it = custom_cursors ().constFind (c);
  return it != custom_cursors ().constEnd () ? it.value () : mq_qcursor ((int) c - 1);
}


/* a fixed-pitch font: the platform's choice when it is one (the offscreen
 * platform and some desktops answer with a proportional font), else
 * fontconfig's "monospace" */
static QFont fixed_pitch_font ()
{
  QFont f = QFontDatabase::systemFont (QFontDatabase::FixedFont);
  if (QFontInfo (f).fixedPitch ()) return f;
  QFont m (QStringLiteral ("monospace"));
  m.setStyleHint (QFont::TypeWriter);
  m.setFixedPitch (true);
  return m;
}

/* the X core fonts by name: the first installed font made to the same
 * metrics (Times, Helvetica and Courier are the PostScript fonts; Nimbus,
 * Liberation and TeX Gyre fonts have their widths), so text takes the room
 * programs laid out for it */
static QString metric_family (const QString &xfamily)
{
  static const QHash<QString, QStringList> alike = {
    { "times", { "Nimbus Roman", "Nimbus Roman No9 L", "Liberation Serif", "TeX Gyre Termes", "Tinos", "Times New Roman", "Times" } },
    { "helvetica", { "Nimbus Sans", "Nimbus Sans L", "Liberation Sans", "TeX Gyre Heros", "Arimo", "Arial", "Helvetica" } },
    { "courier", { "Nimbus Mono PS", "Nimbus Mono L", "Liberation Mono", "TeX Gyre Cursor", "Cousine", "Courier New", "Courier" } },
  };
  static QHash<QString, QString> &found = *new QHash<QString, QString>;   /* outlives the program's static objects */
  auto it = found.constFind (xfamily);
  if (it != found.constEnd ()) return it.value ();
  QString pick;
  const QStringList installed = QFontDatabase::families ();
  for (const QString &f : alike.value (xfamily))
    if (installed.contains (f, Qt::CaseInsensitive)) { pick = f; break; }
  found.insert (xfamily, pick);
  return pick;
}

QFont mq_font_from_xlfd (const QString &name, bool *ok)
{
  QString n = name.trimmed ();
  QFont f = QFontDatabase::systemFont (QFontDatabase::GeneralFont);
  *ok = true;
  QRegularExpression cell ("^(\\d+)x(\\d+)(bold)?$");
  auto m = cell.match (n);
  if (n == "fixed" || m.hasMatch ()) {
    f = fixed_pitch_font ();
    f.setPixelSize (m.hasMatch () ? m.captured (2).toInt () - 2 : 11);
    if (m.hasMatch () && !m.captured (3).isEmpty ()) f.setBold (true);
    return f;
  }
  if (n == "variable") { f.setPixelSize (12); return f; }
  /* XLFD (-foundry-family-weight-slant-width-style-pixel-point-...). Patterns
   * may have fewer fields: '*' matches across '-' (NEdit asks for
   * "-*-courier-medium-r-normal--14-*-*-*-*-iso8859-1"); the leading fields
   * are the ones that matter here */
  QStringList parts = n.split ('-');
  if (n.startsWith ('-') && parts.size () >= 8) {
    QString family = parts[2].toLower ();
    QString alike = metric_family (family);
    if (!alike.isEmpty ()) {
      f.setFamilies ({ alike });
      if (family == "courier") { f.setStyleHint (QFont::TypeWriter); f.setFixedPitch (true); }
    } else if (family == "courier" || family == "fixed" || family.contains ("mono") || family == "lucidatypewriter" || family == "terminal")
      f = fixed_pitch_font ();
    else if (family == "times" || family.contains ("serif") || family == "new century schoolbook" || family == "charter")
      f.setFamilies ({ "Serif", "DejaVu Serif", "Times New Roman" });
    else if (family != "*")
      f.setFamilies ({ parts[2], "Sans Serif" });
    QString weight = parts[3].toLower ();
    if (weight == "bold" || weight == "demibold" || weight == "black") f.setBold (true);
    QString slant = parts[4].toLower ();
    if (slant == "i" || slant == "o") f.setItalic (true);
    bool pok;
    int pixel = parts[7].toInt (&pok);
    if (pok && pixel > 0) f.setPixelSize (pixel);
    else if (parts.size () > 8) {
      /* a point size: the X server picks a bitmap font of the resolution
       * asked, or else the 75 dpi one (the first in its font path) - 12
       * points are 12 pixels, not the 16 of a 96 dpi screen */
      int point = parts[8].toInt (&pok);
      int res = parts.size () > 10 ? parts[10].toInt () : 0;
      if (res <= 0 && parts.size () > 9) res = parts[9].toInt ();
      if (res <= 0) res = 75;
      if (pok && point > 0) f.setPixelSize (qMax (1, qRound (point * res / 720.0)));
    }
    return f;
  }
  if (n.contains ('*') || n.contains ('-')) return f;
  /* fontconfig-style "family-size" or bare family */
  QRegularExpression fs ("^(.+?)[- ](\\d+(?:\\.\\d+)?)$");
  m = fs.match (n);
  if (m.hasMatch ()) { f.setFamilies ({ m.captured (1) }); f.setPointSizeF (m.captured (2).toDouble ()); }
  else f.setFamilies ({ n });
  return f;
}

/* X text metrics: every glyph advances by a whole number of pixels and a
 * string is as wide as the sum of its glyphs (programs such as NEdit place
 * text runs by column x max_bounds.width). Qt's fractional advances are
 * rounded per glyph, and text is drawn glyph by glyph at those positions. */
static int x_advance (const QFont &f, QChar c)
{
  static QHash<QString, QHash<ushort, int>> &cache = *new QHash<QString, QHash<ushort, int>>;   /* outlives the program's static objects */
  QHash<ushort, int> &h = cache[f.key ()];
  auto it = h.constFind (c.unicode ());
  if (it != h.constEnd ()) return it.value ();
  int w = qRound (QFontMetricsF (f).horizontalAdvance (c));
  h.insert (c.unicode (), w);
  return w;
}

static int x_text_width (const QFont &f, const QString &t)
{
  int w = 0;
  for (QChar c : t) w += x_advance (f, c);
  return w;
}

/* a BDF font's struct: its own metrics (make_font_struct sends them here) */
static XFontStruct *bdf_font_struct (Font fid, const MqBdfFont *bf)
{
  auto *fs = (XFontStruct *) calloc (1, sizeof (XFontStruct));
  fs->fid = fid;
  mq_bdf_fill_struct (bf, fs);
  return fs;
}

static XFontStruct *make_font_struct (Font fid, const QFont &f)
{
  if (MqBdfFont *bf = bdf_for (fid)) return bdf_font_struct (fid, bf);
  QFontMetrics fm (f);
  auto *fs = (XFontStruct *) calloc (1, sizeof (XFontStruct));
  fs->fid = fid;
  fs->direction = FontLeftToRight;
  fs->min_char_or_byte2 = 0x20;
  fs->max_char_or_byte2 = 0xff;
  fs->default_char = ' ';
  fs->all_chars_exist = True;
  fs->ascent = fm.ascent ();
  fs->descent = fm.descent ();
  /* per character metrics for Latin-1, and the bounds over them */
  int n = fs->max_char_or_byte2 - fs->min_char_or_byte2 + 1;
  fs->per_char = (XCharStruct *) calloc (n, sizeof (XCharStruct));
  short minw = SHRT_MAX, maxw = 0;
  for (int i = 0; i < n; i++) {
    QChar c (ushort (fs->min_char_or_byte2 + i));
    if (c.unicode () >= 0x7f && c.unicode () < 0xa0) c = QChar (' ');   /* C1 controls: as a space */
    XCharStruct &cs = fs->per_char[i];
    cs.width = (short) x_advance (f, c);
    cs.lbearing = 0;
    cs.rbearing = cs.width;
    cs.ascent = fm.ascent ();
    cs.descent = fm.descent ();
    minw = qMin (minw, cs.width);
    maxw = qMax (maxw, cs.width);
  }
  fs->min_bounds.width = minw;
  fs->min_bounds.rbearing = minw;
  fs->min_bounds.ascent = fm.ascent ();
  fs->min_bounds.descent = fm.descent ();
  fs->max_bounds.width = maxw;
  fs->max_bounds.rbearing = maxw;
  fs->max_bounds.ascent = fm.ascent ();
  fs->max_bounds.descent = fm.descent ();
  return fs;
}

QFont mq_font_for (Font fid)
{
  auto it = fonts ().constFind (fid);
  return it != fonts ().constEnd () ? it.value () : QFontDatabase::systemFont (QFontDatabase::GeneralFont);
}

/* ======================================================================
 * Keysyms
 * ====================================================================== */
static QHash<QByteArray, KeySym> &keysym_names ()
{
  static QHash<QByteArray, KeySym> &h = *new QHash<QByteArray, KeySym>;   /* outlives the program's static objects */
  if (h.isEmpty ()) {
#define KS(n, v) h.insert (n, v);
#include "generated/keysyms.inc"
#undef KS
  }
  return h;
}

extern "C" {

/* ---------- display / screen ---------- */
Display *XOpenDisplay (_Xconst char *name)
{
  if (foreign_caller (__builtin_return_address (0))) {
    static auto real = (decltype (&XOpenDisplay)) mq_real_symbol ("XOpenDisplay");
    if (real) return real (name);
  }
  mq_ensure_app ();
  return mq_display;
}
int XCloseDisplay (Display * a0_) { MQ_FWD (XCloseDisplay, a0_, a0_); return 0; }
char *XDisplayName (_Xconst char *s) { return (char *) (s ? s : ":qt"); }
int XDefaultScreen (Display * a0_) { MQ_FWD (XDefaultScreen, a0_, a0_); return 0; }
Screen *XDefaultScreenOfDisplay (Display * a0_) { MQ_FWD (XDefaultScreenOfDisplay, a0_, a0_); return &s_screen; }
Screen *XScreenOfDisplay (Display * a0_, int a1_) { MQ_FWD (XScreenOfDisplay, a0_, a0_, a1_); return &s_screen; }
Display *XDisplayOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XDisplayOfScreen, a0_, a0_); return mq_display; }
int XScreenNumberOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XScreenNumberOfScreen, a0_, a0_); return 0; }
int XScreenCount (Display * a0_) { MQ_FWD (XScreenCount, a0_, a0_); return 1; }
Window XDefaultRootWindow (Display * a0_) { MQ_FWD (XDefaultRootWindow, a0_, a0_); return ROOT_WINDOW; }
Window XRootWindow (Display * a0_, int a1_) { MQ_FWD (XRootWindow, a0_, a0_, a1_); return ROOT_WINDOW; }
Window XRootWindowOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XRootWindowOfScreen, a0_, a0_); return ROOT_WINDOW; }
int XDisplayWidth (Display * a0_, int a1_) { MQ_FWD (XDisplayWidth, a0_, a0_, a1_); return s_screen.width; }
int XDisplayHeight (Display * a0_, int a1_) { MQ_FWD (XDisplayHeight, a0_, a0_, a1_); return s_screen.height; }
int XDisplayWidthMM (Display * a0_, int a1_) { MQ_FWD (XDisplayWidthMM, a0_, a0_, a1_); return s_screen.mwidth; }
int XDisplayHeightMM (Display * a0_, int a1_) { MQ_FWD (XDisplayHeightMM, a0_, a0_, a1_); return s_screen.mheight; }
int XWidthOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XWidthOfScreen, a0_, a0_); return s_screen.width; }
int XHeightOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XHeightOfScreen, a0_, a0_); return s_screen.height; }
int XWidthMMOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XWidthMMOfScreen, a0_, a0_); return s_screen.mwidth; }
int XHeightMMOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XHeightMMOfScreen, a0_, a0_); return s_screen.mheight; }
int XDefaultDepth (Display * a0_, int a1_) { MQ_FWD (XDefaultDepth, a0_, a0_, a1_); return 24; }
int XDefaultDepthOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XDefaultDepthOfScreen, a0_, a0_); return 24; }
int XDisplayPlanes (Display * a0_, int a1_) { MQ_FWD (XDisplayPlanes, a0_, a0_, a1_); return 24; }
int XPlanesOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XPlanesOfScreen, a0_, a0_); return 24; }
int XDisplayCells (Display * a0_, int a1_) { MQ_FWD (XDisplayCells, a0_, a0_, a1_); return 256; }
int XCellsOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XCellsOfScreen, a0_, a0_); return 256; }
Visual *XDefaultVisual (Display * a0_, int a1_) { MQ_FWD (XDefaultVisual, a0_, a0_, a1_); return &s_visual; }
Visual *XDefaultVisualOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XDefaultVisualOfScreen, a0_, a0_); return &s_visual; }
Colormap XDefaultColormap (Display * a0_, int a1_) { MQ_FWD (XDefaultColormap, a0_, a0_, a1_); return DEFAULT_COLORMAP; }
Colormap XDefaultColormapOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XDefaultColormapOfScreen, a0_, a0_); return DEFAULT_COLORMAP; }
unsigned long XBlackPixel (Display * a0_, int a1_) { MQ_FWD (XBlackPixel, a0_, a0_, a1_); return 0; }
unsigned long XWhitePixel (Display * a0_, int a1_) { MQ_FWD (XWhitePixel, a0_, a0_, a1_); return 0xffffff; }
unsigned long XBlackPixelOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XBlackPixelOfScreen, a0_, a0_); return 0; }
unsigned long XWhitePixelOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XWhitePixelOfScreen, a0_, a0_); return 0xffffff; }
GC XDefaultGC (Display * a0_, int a1_) { MQ_FWD (XDefaultGC, a0_, a0_, a1_); return s_default_gc; }
GC XDefaultGCOfScreen (Screen * a0_) { MQ_FWD_SCREEN (XDefaultGCOfScreen, a0_, a0_); return s_default_gc; }
char *XServerVendor (Display * a0_) { MQ_FWD (XServerVendor, a0_, a0_); return (char *) "Motif on Qt"; }
int XVendorRelease (Display * a0_) { MQ_FWD (XVendorRelease, a0_, a0_); return 1; }
int XProtocolVersion (Display * a0_) { MQ_FWD (XProtocolVersion, a0_, a0_); return 11; }
int XProtocolRevision (Display * a0_) { MQ_FWD (XProtocolRevision, a0_, a0_); return 0; }
long XMaxRequestSize (Display * a0_) { MQ_FWD (XMaxRequestSize, a0_, a0_); return 65535; }
/* drawing goes to Qt, which has no request size limit: answer as a server
   with BIG-REQUESTS does (programs size their polyline batches by it) */
long XExtendedMaxRequestSize (Display * a0_) { MQ_FWD (XExtendedMaxRequestSize, a0_, a0_); return 4194303; }
/* the depths images and pixmaps come in: bitmaps, and the 24-bit visual
   stored as 32 bits a pixel (what XCreateImage and XPutImage use) */
XPixmapFormatValues *XListPixmapFormats (Display *d, int *count)
{
  MQ_FWD (XListPixmapFormats, d, d, count);
  auto *f = (XPixmapFormatValues *) malloc (2 * sizeof (XPixmapFormatValues));
  f[0] = { 1, 1, 32 };
  f[1] = { 24, 32, 32 };
  if (count) *count = 2;
  return f;
}
VisualID XVisualIDFromVisual (Visual *v) { return v ? v->visualid : 0; }
int XFlush (Display * a0_) { MQ_FWD (XFlush, a0_, a0_); return 0; }
int XBell (Display * a0_, int a1_) { MQ_FWD (XBell, a0_, a0_, a1_); QApplication::beep (); return 0; }
int XFree (void *data) { free (data); return 1; }
int XNoOp (Display * a0_) { MQ_FWD (XNoOp, a0_, a0_); return 0; }
/* Xlib's debugging switch (programs set it to run synchronously; every
 * request is synchronous here) */
extern "C" { int _Xdebug = 0; }
int (*XSynchronize (Display *, Bool)) (Display *) { return nullptr; }
/* requests are carried out at once here, so there is nothing to run the
 * after function after: it is kept for the program to read back */
int (*XSetAfterFunction (Display *d, int (*fn) (Display *))) (Display *)
{
  static QHash<Display *, int (*) (Display *)> &after = *new QHash<Display *, int (*) (Display *)>;   /* outlives the program's static objects */
  if (!d) return nullptr;
  int (*old) (Display *) = after.value (d);
  after[d] = fn;
  return old;
}
/* no event is ever frozen (grabs here are asynchronous) */
int XAllowEvents (Display * a0_, int a1_, Time a2_) { MQ_FWD (XAllowEvents, a0_, a0_, a1_, a2_); return 1; }
/* Qt scales cursors to any size */
Status XQueryBestCursor (Display * a0_, Drawable, unsigned int w, unsigned int h, unsigned int *rw, unsigned int *rh)
{ *rw = w; *rh = h; return 1; }
int (*XSetErrorHandler (XErrorHandler)) (Display *, XErrorEvent *) { return nullptr; }
int (*XSetIOErrorHandler (XIOErrorHandler)) (Display *) { return nullptr; }

int *XListDepths (Display * a0_, int a1_, int *count)
{ MQ_FWD (XListDepths, a0_, a0_, a1_, count);
  int *d = (int *) malloc (2 * sizeof (int));
  d[0] = 24; d[1] = 1;
  if (count) *count = 2;
  return d;
}

XVisualInfo *XGetVisualInfo (Display * a0_, long a1_, XVisualInfo * a2_, int *n)
{ MQ_FWD (XGetVisualInfo, a0_, a0_, a1_, a2_, n);
  auto *vi = (XVisualInfo *) calloc (1, sizeof (XVisualInfo));
  vi->visual = &s_visual;
  vi->visualid = s_visual.visualid;
  vi->depth = 24;
  vi->c_class = TrueColor;
  vi->red_mask = 0xff0000; vi->green_mask = 0xff00; vi->blue_mask = 0xff;
  vi->colormap_size = 256;
  vi->bits_per_rgb = 8;
  if (n) *n = 1;
  return vi;
}

Status XMatchVisualInfo (Display * a0_, int a1_, int depth, int c_class, XVisualInfo *vi)
{ MQ_FWD (XMatchVisualInfo, a0_, a0_, a1_, depth, c_class, vi);
  if (depth != 24 || (c_class != TrueColor && c_class != DirectColor)) return 0;
  memset (vi, 0, sizeof (*vi));
  vi->visual = &s_visual; vi->visualid = s_visual.visualid; vi->depth = 24; vi->c_class = TrueColor;
  vi->red_mask = 0xff0000; vi->green_mask = 0xff00; vi->blue_mask = 0xff; vi->colormap_size = 256; vi->bits_per_rgb = 8;
  return 1;
}

/* ---------- atoms ---------- */
static QHash<QByteArray, Atom> &atoms ()
{
  static QHash<QByteArray, Atom> &h = *new QHash<QByteArray, Atom>;   /* outlives the program's static objects */
  if (h.isEmpty ()) {
    static const char *predefined[] = { nullptr, "PRIMARY", "SECONDARY", "ARC", "ATOM", "BITMAP", "CARDINAL", "COLORMAP",
      "CURSOR", "CUT_BUFFER0", "CUT_BUFFER1", "CUT_BUFFER2", "CUT_BUFFER3", "CUT_BUFFER4", "CUT_BUFFER5", "CUT_BUFFER6",
      "CUT_BUFFER7", "DRAWABLE", "FONT", "INTEGER", "PIXMAP", "POINT", "RECTANGLE", "RESOURCE_MANAGER", "RGB_COLOR_MAP",
      "RGB_BEST_MAP", "RGB_BLUE_MAP", "RGB_DEFAULT_MAP", "RGB_GRAY_MAP", "RGB_GREEN_MAP", "RGB_RED_MAP", "STRING",
      "VISUALID", "WINDOW", "WM_COMMAND", "WM_HINTS", "WM_CLIENT_MACHINE", "WM_ICON_NAME", "WM_ICON_SIZE", "WM_NAME",
      "WM_NORMAL_HINTS", "WM_SIZE_HINTS", "WM_ZOOM_HINTS", "MIN_SPACE", "NORM_SPACE", "MAX_SPACE", "END_SPACE",
      "SUPERSCRIPT_X", "SUPERSCRIPT_Y", "SUBSCRIPT_X", "SUBSCRIPT_Y", "UNDERLINE_POSITION", "UNDERLINE_THICKNESS",
      "STRIKEOUT_ASCENT", "STRIKEOUT_DESCENT", "ITALIC_ANGLE", "X_HEIGHT", "QUAD_WIDTH", "WEIGHT", "POINT_SIZE",
      "RESOLUTION", "COPYRIGHT", "NOTICE", "FONT_NAME", "FAMILY_NAME", "FULL_NAME", "CAP_HEIGHT", "WM_CLASS",
      "WM_TRANSIENT_FOR" };
    for (int i = 1; i < (int) (sizeof predefined / sizeof *predefined); i++) h.insert (predefined[i], i);
  }
  return h;
}

Atom XInternAtom (Display * a0_, _Xconst char *name, Bool only_if_exists)
{ MQ_FWD (XInternAtom, a0_, a0_, name, only_if_exists);
  if (!name) return None;
  auto it = atoms ().constFind (name);
  if (it != atoms ().constEnd ()) return it.value ();
  if (only_if_exists) return None;
  Atom a = 1000 + atoms ().size ();
  atoms ().insert (name, a);
  return a;
}

Status XInternAtoms (Display *d, char **names, int count, Bool only_if_exists, Atom *out)
{ MQ_FWD (XInternAtoms, d, d, names, count, only_if_exists, out);
  for (int i = 0; i < count; i++) out[i] = XInternAtom (d, names[i], only_if_exists);
  return 1;
}

char *XGetAtomName (Display * a0_, Atom atom)
{ MQ_FWD (XGetAtomName, a0_, a0_, atom);
  for (auto it = atoms ().constBegin (); it != atoms ().constEnd (); ++it)
    if (it.value () == atom) return strdup (it.key ().constData ());
  return nullptr;
}

/* ---------- windows a program creates ----------
 * XCreateWindow makes one of these: it shows its backing image, and turns
 * what happens to it into X events in the queue (xt_events.cpp), for the
 * events the program selected (XSelectInput), as an X server would:
 * pointer and key events go to the innermost window that selected them,
 * else up to its parents; Expose when it is shown, resized or cleared with
 * exposures; ConfigureNotify, MapNotify, UnmapNotify; a close request is
 * WM_DELETE_WINDOW where the program asked for it. Programs that read
 * events with XNextEvent (XForms and plain Xlib programs) need these. */
static Atom s_wm_protocols, s_wm_delete_window, s_wm_take_focus;

/* Passive grabs (XGrabKey, XGrabButton): a key or button pressed in a
 * window or its subwindows goes to the outermost window that grabbed it,
 * which then keeps the pointer until the buttons are released. Keycodes
 * are XKeysymToKeycode's, as are events' (mq_keysym_keycode). */
struct MqPassiveGrab { Window w; unsigned code; unsigned mods; long mask; bool owner; };
static QList<MqPassiveGrab> &key_grabs () { static QList<MqPassiveGrab> g; return g; }
static QList<MqPassiveGrab> &button_grabs () { static QList<MqPassiveGrab> g; return g; }
static bool grab_matches (const MqPassiveGrab &g, Window w, unsigned code, unsigned state)
{
  const unsigned mods = state & (ShiftMask | LockMask | ControlMask | Mod1Mask | Mod2Mask | Mod3Mask | Mod4Mask | Mod5Mask);
  return g.w == w && (g.code == code || g.code == AnyKey) && (g.mods == AnyModifier || g.mods == mods);
}
static void ungrab (QList<MqPassiveGrab> &list, Window w, unsigned code, unsigned mods)
{
  list.removeIf ([&] (const MqPassiveGrab &g) {
    return g.w == w && (code == AnyKey || g.code == code) && (mods == AnyModifier || g.mods == mods);
  });
}

class MqXWindow : public QWidget {
public:
  Window id;
  bool exposed = false;
  bool inside = false;   /* the pointer is in the window (EnterNotify sent) */
  MqXWindow (Window win, QWidget *parent) : QWidget (parent), id (win)
  {
    setAttribute (Qt::WA_OpaquePaintEvent);
    setMouseTracking (true);   /* what the program selected decides */
    setFocusPolicy (parent ? Qt::NoFocus : Qt::StrongFocus);
  }
  long mask () const { auto it = drawables ().constFind (id); return it == drawables ().constEnd () ? 0 : it->event_mask; }
  static MqXWindow *of (QWidget *w) { return dynamic_cast<MqXWindow *> (w); }
  void queue (XEvent &xe)
  {
    xe.xany.display = mq_display;
    if (!xe.xany.window) xe.xany.window = id;
    mq_queue_xevent (xe);
  }
  /* pointer and key events: to this window or the nearest parent that
   * selected them, in that window's coordinates */
  void deliver (XEvent &xe, bool propagate = true)
  {
    EventMask m = mq_event_mask_for (&xe);
    Window sub = None;
    for (MqXWindow *t = this; t; ) {
      if (t->mask () & m) {
        xe.xany.window = t->id;
        xe.xbutton.subwindow = sub;
        t->queue (xe);
        return;
      }
      if (!propagate || t->isWindow ()) return;
      MqXWindow *up = of (t->parentWidget ());
      if (!up) return;
      xe.xbutton.x += t->x ();
      xe.xbutton.y += t->y ();
      sub = t->id;
      t = up;
    }
  }
  void input (QEvent *e)
  {
    /* X announces the pointer before it moves or clicks in a window
     * (XForms sends a press to the form the pointer last entered); Qt's
     * Enter can come later, or not at all for synthesized input */
    if (!inside && e->type () != QEvent::MouseButtonRelease) {
      auto *me = static_cast<QMouseEvent *> (e);
      QEnterEvent enter (me->position (), me->scenePosition (), me->globalPosition ());
      enterEvent (&enter);
    }
    XEvent xe;
    if (!mq_qt_to_xevent_win (id, this, e, &xe)) return;
    static QPointer<MqXWindow> active;   /* the window holding an activated button grab */
    if (xe.type == ButtonPress && !active)
      active = passive_grab (this, button_grabs (), xe.xbutton.button, xe.xbutton.state);
    if (active && (xe.type == ButtonPress || xe.type == ButtonRelease || xe.type == MotionNotify)) {
      QPoint p = active->mapFromGlobal (QCursor::pos ());
      xe.xbutton.x = p.x ();
      xe.xbutton.y = p.y ();
      xe.xbutton.window = active->id;
      xe.xbutton.subwindow = None;
      MqXWindow *g = active;
      /* the last button up ends the grab (state still holds it) */
      if (xe.type == ButtonRelease && !(xe.xbutton.state & ~(Button1Mask << (xe.xbutton.button - 1)) & (Button1Mask | Button2Mask | Button3Mask | Button4Mask | Button5Mask)))
        active = nullptr;
      g->queue (xe);
      return;
    }
    deliver (xe);
  }
protected:
  void paintEvent (QPaintEvent *pe) override
  {
    QVariant pending = property ("_mq_expose");
    if (!exposed || pending.isValid ()) {
      QRect r = exposed ? pending.value<QRegion> ().boundingRect () : rect ();
      exposed = true;
      setProperty ("_mq_expose", QVariant ());
      if (mask () & ExposureMask) {
        XEvent xe;
        memset (&xe, 0, sizeof xe);
        xe.xexpose.type = Expose;
        xe.xexpose.x = r.x ();
        xe.xexpose.y = r.y ();
        xe.xexpose.width = r.width ();
        xe.xexpose.height = r.height ();
        queue (xe);
      }
    }
    QPainter p (this);
    QImage *img = mq_window_image (id, true);
    if (!img) return;
    qreal d = img->devicePixelRatio ();
    QRectF src (pe->rect ().x () * d, pe->rect ().y () * d, pe->rect ().width () * d, pe->rect ().height () * d);
    p.drawImage (QRectF (pe->rect ()), *img, src);
    /* the borders of child windows */
    for (QObject *o : children ()) {
      MqXWindow *c = of (qobject_cast<QWidget *> (o));
      if (!c || c->isWindow () || !c->isVisible ()) continue;
      auto it = drawables ().constFind (c->id);
      if (it == drawables ().constEnd () || it->border_width <= 0) continue;
      int b = it->border_width;
      QRect g = c->geometry ();
      QRegion ring = QRegion (g.adjusted (-b, -b, b, b)) - QRegion (g);
      p.setClipRegion (ring & pe->region ());
      p.fillRect (g.adjusted (-b, -b, b, b), mq_color (it->border_pixel));
    }
  }
public:
  void border_changed ()   /* a child moved or resized: its parent repaints the border */
  {
    if (isWindow () || !parentWidget ()) return;
    int b = border_of (id);
    QRect now = geometry ().adjusted (-b - 1, -b - 1, b + 1, b + 1);
    parentWidget ()->update (now.united (last_outer));
    last_outer = now;
  }
  QRect last_outer;
  /* the geometry X last reported (or the window was created with): a
   * ConfigureNotify only when it changes, as from a server. Qt sends a
   * resize and a move event when a window is first shown; FOX forwards a
   * child's configure to its target, and a 1x1 child never configured
   * resized xfi's main window to 1x1. */
  QRect x_geometry () const
  {
    QPoint at = isWindow () ? geometry ().topLeft () : pos ();
    int b = border_of (id);
    return QRect (at.x () - b, at.y () - b, width (), height ());
  }
  void note_geometry () { cfg_last = x_geometry (); cfg_border = border_of (id); }
  QRect cfg_last;
  int cfg_border = -1;
protected:
  void structure (int type)
  {
    XEvent xe;
    memset (&xe, 0, sizeof xe);
    xe.type = type;
    if (type == ConfigureNotify) {
      QRect g = x_geometry ();
      int b = border_of (id);
      if (g == cfg_last && b == cfg_border) return;
      cfg_last = g;
      cfg_border = b;
      if (!(mask () & StructureNotifyMask)) return;
      xe.xconfigure.event = id;
      xe.xconfigure.x = g.x ();
      xe.xconfigure.y = g.y ();
      xe.xconfigure.border_width = b;
      xe.xconfigure.width = g.width ();
      xe.xconfigure.height = g.height ();
    } else {
      if (!(mask () & StructureNotifyMask)) return;
      xe.xmap.event = id;
    }
    xe.xany.window = id;
    queue (xe);
  }
  void resizeEvent (QResizeEvent *e) override
  {
    mq_window_resize (id, e->size ().width (), e->size ().height ());
    border_changed ();
    exposed = false;
    structure (ConfigureNotify);
    update ();
  }
  void moveEvent (QMoveEvent *) override { if (isWindow ()) structure (ConfigureNotify); else border_changed (); }
  void showEvent (QShowEvent *) override
  {
    exposed = false;
    structure (MapNotify);
    /* no window manager on the offscreen platform: activate a mapped
     * top-level window as one would (XView frames wait for WM_TAKE_FOCUS) */
    if (isWindow () && !testAttribute (Qt::WA_ShowWithoutActivating)
        && !(windowFlags () & (Qt::ToolTip | Qt::Popup) & ~Qt::Window)
        && QGuiApplication::platformName () == QLatin1String ("offscreen"))
      QTimer::singleShot (0, this, [this] () { if (isVisible ()) activateWindow (); });
  }
  void hideEvent (QHideEvent *) override { structure (UnmapNotify); }
  void closeEvent (QCloseEvent *ce) override
  {
    auto it = drawables ().constFind (id);
    if (it == drawables ().constEnd () || !it->delete_protocol) return;
    ce->ignore ();
    XEvent xe;
    memset (&xe, 0, sizeof xe);
    xe.xclient.type = ClientMessage;
    xe.xclient.message_type = s_wm_protocols;
    xe.xclient.format = 32;
    xe.xclient.data.l[0] = s_wm_delete_window;
    xe.xclient.data.l[1] = CurrentTime;
    queue (xe);
  }
  /* a window manager offers WM_TAKE_FOCUS clients the focus when their
   * window is activated: they set it on a window inside (XView's panels) */
  void changeEvent (QEvent *ce) override
  {
    QWidget::changeEvent (ce);
    if (ce->type () != QEvent::ActivationChange || !isWindow () || !isActiveWindow ()) return;
    auto it = drawables ().constFind (id);
    if (it == drawables ().constEnd () || !it->take_focus_protocol || !s_wm_take_focus) return;
    XEvent xe;
    memset (&xe, 0, sizeof xe);
    xe.xclient.type = ClientMessage;
    xe.xclient.message_type = s_wm_protocols;
    xe.xclient.format = 32;
    xe.xclient.data.l[0] = s_wm_take_focus;
    xe.xclient.data.l[1] = CurrentTime;
    queue (xe);
  }
  void mousePressEvent (QMouseEvent *e) override { input (e); }
  void mouseDoubleClickEvent (QMouseEvent *e) override { input (e); }
  void mouseReleaseEvent (QMouseEvent *e) override { input (e); }
  void mouseMoveEvent (QMouseEvent *e) override { input (e); }
  /* keys reach the top-level window that has the focus; X sends them to
   * the window under the pointer inside it (or the focus window) */
  void key (QKeyEvent *e)
  {
    XEvent xe;
    if (!mq_qt_to_xevent_win (id, this, e, &xe)) return;
    MqXWindow *target = this;
    if (QWidget *c = childAt (mapFromGlobal (QCursor::pos ()))) {
      for (QWidget *w = c; w && w != this; w = w->parentWidget ())
        if (MqXWindow *x = of (w)) { target = x; break; }
    }
    if (target != this) {
      QPoint p = target->mapFromGlobal (QCursor::pos ());
      xe.xkey.x = p.x ();
      xe.xkey.y = p.y ();
    }
    if (MqXWindow *g = passive_grab (target, key_grabs (), xe.xkey.keycode & 0xff, xe.xkey.state)) {
      QPoint p = g->mapFromGlobal (QCursor::pos ());
      xe.xkey.x = p.x ();
      xe.xkey.y = p.y ();
      xe.xkey.window = g->id;
      g->queue (xe);
      return;
    }
    target->deliver (xe);
  }
  /* the outermost window from here up with a passive grab for this */
  static MqXWindow *passive_grab (MqXWindow *from, const QList<MqPassiveGrab> &grabs, unsigned code, unsigned state)
  {
    if (grabs.isEmpty ()) return nullptr;
    MqXWindow *found = nullptr;
    for (MqXWindow *t = from; t; t = t->isWindow () ? nullptr : of (t->parentWidget ()))
      for (const MqPassiveGrab &g : grabs)
        if (grab_matches (g, t->id, code, state)) { found = t; break; }
    return found;
  }
  void keyPressEvent (QKeyEvent *e) override { key (e); }
  void keyReleaseEvent (QKeyEvent *e) override { key (e); }
  void enterEvent (QEnterEvent *e) override
  {
    if (inside) return;
    inside = true;
    /* the pointer left the windows of other top-levels on the way (Qt does
     * not always say so: a window that opens under the pointer) */
    for (QWidget *top : QApplication::topLevelWidgets ()) {
      if (top == window ()) continue;
      /* (findChildren<MqXWindow *> needs Q_OBJECT on newer Qt) */
      QList<QWidget *> wins = top->findChildren<QWidget *> ();
      wins.prepend (top);
      for (QWidget *w : wins)
        if (MqXWindow *x = of (w); x && x->inside) { QEvent leave (QEvent::Leave); x->leaveEvent (&leave); }
    }
    XEvent xe;
    if (mq_qt_to_xevent_win (id, this, e, &xe)) deliver (xe, false);
  }
  void leaveEvent (QEvent *e) override
  {
    if (!inside) return;
    inside = false;
    XEvent xe;
    if (mq_qt_to_xevent_win (id, this, e, &xe)) deliver (xe, false);
  }
  /* a Qt widget inside (mq_widgets.h) taking the focus or giving it back
   * is no focus change for the X window */
  bool child_focus_ = false;
  bool x_focus_ = false;         /* the X window has the focus (FocusIn sent) */
  void focusInEvent (QFocusEvent *e) override
  {
    if (child_focus_) { child_focus_ = false; return; }
    x_focus_ = true;
    XEvent xe; if (mq_qt_to_xevent_win (id, this, e, &xe)) deliver (xe, false);
  }
  void focusOutEvent (QFocusEvent *e) override
  {
    QWidget *f = QApplication::focusWidget ();
    if (f && f != this && isAncestorOf (f) && !of (f)) { child_focus_ = true; return; }
    x_focus_ = false;
    XEvent xe; if (mq_qt_to_xevent_win (id, this, e, &xe)) deliver (xe, false);
  }
public:
  /* a Qt widget inside took the focus from outside the X window (the
   * window had not had it): in X the window gets it; and gave it to
   * something outside: the window loses it */
  void child_took_focus ()
  {
    if (x_focus_) { child_focus_ = true; return; }
    x_focus_ = child_focus_ = true;
    QFocusEvent fe (MQ_QFocusIn, Qt::OtherFocusReason);
    XEvent xe; if (mq_qt_to_xevent_win (id, this, &fe, &xe)) deliver (xe, false);
  }
  void child_gave_focus ()
  {
    QWidget *f = QApplication::focusWidget ();
    if (f && (f == this || isAncestorOf (f))) return;   /* still inside */
    if (!x_focus_) return;
    x_focus_ = child_focus_ = false;
    QFocusEvent fe (MQ_QFocusOut, Qt::OtherFocusReason);
    XEvent xe; if (mq_qt_to_xevent_win (id, this, &fe, &xe)) deliver (xe, false);
  }
  /* the window was deactivated or activated while the Qt widget inside
   * had the focus: the X window loses or gets it */
  void child_focus (bool in)
  {
    if (child_focus_ == in) return;
    child_focus_ = in;
    x_focus_ = in;
    QFocusEvent fe (in ? MQ_QFocusIn : MQ_QFocusOut, Qt::ActiveWindowFocusReason);
    XEvent xe; if (mq_qt_to_xevent_win (id, this, &fe, &xe)) deliver (xe, false);
  }
protected:
  bool focusNextPrevChild (bool) override { return false; }   /* Tab is a key like any other */
  /* input methods: committed text arrives as key presses (xim.cpp) */
  void inputMethodEvent (QInputMethodEvent *e) override { mq_im_event (this, e); }
};

void mq_window_child_focus (QWidget *top, bool in)
{
  if (MqXWindow *x = MqXWindow::of (top)) x->child_focus (in);
}

/* a Qt widget inside an X window (mq_widgets.h) got or lost the focus */
void mq_xwindow_child_focus_changed (QWidget *child, bool in)
{
  for (QWidget *p = child ? child->parentWidget () : nullptr; p; p = p->parentWidget ())
    if (MqXWindow *x = MqXWindow::of (p)) {
      if (in) x->child_took_focus ();
      else x->child_gave_focus ();
      return;
    }
}

/* ---------- windows ---------- */
static Window create_window (Window parent, int x, int y, unsigned int w, unsigned int h, unsigned long background,
                             XSetWindowAttributes *attrs, unsigned long valuemask, int bw = 0, unsigned long border = 0)
{
  if (!s_wm_protocols) {
    s_wm_protocols = XInternAtom (mq_display, "WM_PROTOCOLS", False);
    s_wm_delete_window = XInternAtom (mq_display, "WM_DELETE_WINDOW", False);
    s_wm_take_focus = XInternAtom (mq_display, "WM_TAKE_FOCUS", False);
  }
  Window id = alloc_id ();
  DrawableRec &r = drawables ()[id];
  QWidget *pw = parent == ROOT_WINDOW ? nullptr : window_widget (parent);
  auto *qw = new MqXWindow (id, pw);
  /* menus and other windows the window manager must leave alone */
  if (!pw && attrs && (valuemask & CWOverrideRedirect) && attrs->override_redirect)
    qw->setWindowFlags (Qt::ToolTip | Qt::FramelessWindowHint | Qt::BypassWindowManagerHint);
  if (pw) { r.border_width = qMax (0, bw); r.border_pixel = border; }
  if (attrs && (valuemask & CWBorderPixel)) r.border_pixel = attrs->border_pixel;
  int b = pw ? r.border_width : 0;
  qw->setGeometry (x + b, y + b, qMax (1u, w), qMax (1u, h));
  r.qw = qw;
  qw->note_geometry ();
  r.background = background;
  if (attrs && (valuemask & CWEventMask)) r.event_mask = attrs->event_mask;
  if (attrs && (valuemask & CWCursor) && attrs->cursor) qw->setCursor (cursor_for (attrs->cursor));
  return id;
}

Window XCreateSimpleWindow (Display * a0_, Window parent, int x, int y, unsigned int w, unsigned int h, unsigned int a6_, unsigned long a7_, unsigned long background)
{ MQ_FWD (XCreateSimpleWindow, a0_, a0_, parent, x, y, w, h, a6_, a7_, background);
  return create_window (parent, x, y, w, h, background, nullptr, 0, (int) a6_, a7_);
}

Window XCreateWindow (Display *d, Window parent, int x, int y, unsigned int w, unsigned int h, unsigned int bw, int a7_, unsigned int a8_, Visual * a9_, unsigned long valuemask, XSetWindowAttributes *attrs)
{ MQ_FWD (XCreateWindow, d, d, parent, x, y, w, h, bw, a7_, a8_, a9_, valuemask, attrs);
  unsigned long bg = attrs && (valuemask & CWBackPixel) ? attrs->background_pixel : 0xffffff;
  return create_window (parent, x, y, w, h, bg, attrs, valuemask, (int) bw);
}

int XDestroyWindow (Display * a0_, Window w)
{ MQ_FWD (XDestroyWindow, a0_, a0_, w);
  auto it = drawables ().find (w);
  if (it == drawables ().end ()) return 0;
  /* hidden now: the deferred delete waits for a Qt event loop, which
   * toolkits running their own loop (XView, XForms) may never return to
   * (a destroyed XView scroll bar stayed on screen) */
  if (!it->widget && it->qw) { it->qw->hide (); it->qw->deleteLater (); }
  drawables ().erase (it);
  return 1;
}

/* Programs on plain Xlib (XForms ones) often exit() from a callback with
 * their windows still open, some just destroyed (deleteLater). Qt's own
 * exit-time cleanup then deletes those after the platform plugin has freed
 * its window data (musl crashes). Delete them first: atexit handlers run
 * last-registered first, so this one is registered once a platform window
 * exists. */
/* the program is exiting: Qt's statics may be gone (mq_widgets.cpp's
 * fields skip their focus-out handling) */
bool mq_exiting = false;

static void xwindows_at_exit ()
{
  if (!qApp) return;
  mq_exiting = true;
  QCoreApplication::sendPostedEvents (nullptr, QEvent::DeferredDelete);
  /* one may take others with it (a combo box's list is a window too) */
  QList<QPointer<QWidget>> tops;
  for (QWidget *tl : QApplication::topLevelWidgets ()) tops << tl;
  for (const QPointer<QWidget> &tl : tops)
    if (tl && MqXWindow::of (tl)) delete tl.data ();
}

/* Qt statics created later (a QFileDialog's, mq_file_dialog) are
 * destroyed before an earlier handler runs: registered again then */
void mq_xwindows_exit_late ()
{
  static int registered = 0;
  if (registered < 64) { registered++; atexit (xwindows_at_exit); }
}

int XMapWindow (Display * a0_, Window w)
{ MQ_FWD (XMapWindow, a0_, a0_, w);
  if (Widget wd = mq_widget_for_window (w)) {
    if (R (wd)->klass->kind & K_SHELL) mq_popup_shell (wd, true);
    else if (QWidget *qw = mq_qw (wd)) qw->show ();
  } else if (QWidget *qw = window_widget (w)) {
    qw->show ();
    static bool registered = false;
    if (!registered && qw->windowHandle ()) {
      registered = true;
      /* Qt's per-thread OpenGL context storage, used by every QWindow's
       * destructor, is made on first use: made now, so it outlives this
       * handler (a tooltip or dialog painting first made it later) */
#if QT_CONFIG(opengl)
      (void) QOpenGLContext::currentContext ();
#endif
      atexit (xwindows_at_exit);
    }
  }
  return 1;
}

int XMapRaised (Display *d, Window w) { MQ_FWD (XMapRaised, d, d, w); XMapWindow (d, w); if (QWidget *qw = window_widget (w)) qw->raise (); return 1; }
/* the managed widgets among the children (Athena's Box unmaps them while
 * it moves them, then maps them all again) */
int XMapSubwindows (Display * a0_, Window w)
{ MQ_FWD (XMapSubwindows, a0_, a0_, w);
  QWidget *qw = window_widget (w);
  if (!qw) return 1;
  for (QObject *o : qw->children ()) {
    QWidget *c = qobject_cast<QWidget *> (o);
    if (!c || c->isWindow ()) continue;
    if (Widget xw = mq_from_qobject (c)) { if (mq_qw (xw) == c && R (xw)->managed) mq_sync_visible (xw); }
  }
  return 1;
}

int XUnmapWindow (Display * a0_, Window w)
{ MQ_FWD (XUnmapWindow, a0_, a0_, w);
  if (QWidget *qw = window_widget (w)) qw->hide ();
  return 1;
}

int XRaiseWindow (Display * a0_, Window w) { MQ_FWD (XRaiseWindow, a0_, a0_, w); if (QWidget *qw = window_widget (w)) qw->raise (); return 1; }
int XLowerWindow (Display * a0_, Window w) { MQ_FWD (XLowerWindow, a0_, a0_, w); if (QWidget *qw = window_widget (w)) qw->lower (); return 1; }
int XIconifyWindow (Display * a0_, Window w, int a2_) { MQ_FWD (XIconifyWindow, a0_, a0_, w, a2_); if (QWidget *qw = window_widget (w)) qw->window ()->showMinimized (); return 1; }
int XMoveWindow (Display * a0_, Window w, int x, int y) { MQ_FWD (XMoveWindow, a0_, a0_, w, x, y); if (QWidget *qw = window_widget (w)) qw->move (x + border_of (w), y + border_of (w)); return 1; }
int XResizeWindow (Display * a0_, Window w, unsigned int width, unsigned int height) { MQ_FWD (XResizeWindow, a0_, a0_, w, width, height); if (QWidget *qw = window_widget (w)) qw->resize (width, height); return 1; }
int XConfigureWindow (Display * a0_, Window w, unsigned int mask, XWindowChanges *c)
{ MQ_FWD (XConfigureWindow, a0_, a0_, w, mask, c);
  QWidget *qw = window_widget (w);
  if (!qw || !c) return 1;
  int b = border_of (w);
  QRect g = qw->geometry ().translated (-b, -b);   /* X's position: the border's corner */
  if (mask & CWX) g.moveLeft (c->x);
  if (mask & CWY) g.moveTop (c->y);
  if (mask & CWWidth) g.setWidth (c->width);
  if (mask & CWHeight) g.setHeight (c->height);
  if ((mask & CWBorderWidth) && !qw->isWindow ()) {
    drawables ()[w].border_width = qMax (0, c->border_width);
    b = c->border_width;
  }
  if (mask & (CWX | CWY | CWWidth | CWHeight | CWBorderWidth)) qw->setGeometry (g.translated (b, b));
  if (mask & CWBorderWidth) if (MqXWindow *x = MqXWindow::of (qw)) x->border_changed ();
  if (mask & CWStackMode) { if (c->stack_mode == Above) qw->raise (); else if (c->stack_mode == Below) qw->lower (); }
  return 1;
}

/* the window manager's job on X; here the window simply goes */
Status XWithdrawWindow (Display *d, Window w, int screen)
{ MQ_FWD (XWithdrawWindow, d, d, w, screen);
  if (QWidget *qw = window_widget (w)) qw->window ()->hide ();
  return 1;
}

/* windows of other programs cannot be adopted (DDD's "swallowing") */
/* the window's Qt widget moves under the new parent's (Xaw's Viewport puts
 * its child's window in its clip window: as a sibling stacked under the
 * clip window it would be hidden) */
int XReparentWindow (Display * a0_, Window a1_, Window a2_, int a3_, int a4_)
{ MQ_FWD (XReparentWindow, a0_, a0_, a1_, a2_, a3_, a4_);
  QWidget *qw = window_widget (a1_), *np = window_widget (a2_);
  if (!qw || !np || qw == np || qw->parentWidget () == np) return 1;
  bool shown = !qw->isHidden ();
  qw->setParent (np);
  qw->move (a3_ + border_of (a1_), a4_ + border_of (a1_));
  if (shown) qw->show ();
  return 1;
}

int XMoveResizeWindow (Display * a0_, Window w, int x, int y, unsigned int width, unsigned int height)
{ MQ_FWD (XMoveResizeWindow, a0_, a0_, w, x, y, width, height);
  if (QWidget *qw = window_widget (w)) qw->setGeometry (x + border_of (w), y + border_of (w), width, height);
  return 1;
}

int XClearArea (Display * a0_, Window w, int x, int y, unsigned int width, unsigned int height, Bool exposures)
{ MQ_FWD (XClearArea, a0_, a0_, w, x, y, width, height, exposures);
  QImage *img = mq_window_image (w, true);
  if (!img) return 0;
  QWidget *qw = window_widget (w);
  QSize logical = img->deviceIndependentSize ().toSize ();
  if (!width) width = logical.width () - x;
  if (!height) height = logical.height () - y;
  QColor bg = window_background (drawables ()[w], qw);
  {
    QPainter p (img);
    p.fillRect (x, y, width, height, bg);
  }
  if (exposures && qw) {
    QVariant pending = qw->property ("_mq_expose");
    QRegion r = pending.isValid () ? pending.value<QRegion> () : QRegion ();
    r += QRect (x, y, width, height);
    qw->setProperty ("_mq_expose", QVariant::fromValue (r));
  }
  mq_window_flush (w);
  return 1;
}

int XClearWindow (Display *d, Window w) { MQ_FWD (XClearWindow, d, d, w); return XClearArea (d, w, 0, 0, 0, 0, False); }

int XSetWindowBackground (Display * a0_, Window w, unsigned long pixel)
{ MQ_FWD (XSetWindowBackground, a0_, a0_, w, pixel);
  if (Widget wd = mq_widget_for_window (w)) XtVaSetValues (wd, XmNbackground, (XtArgVal) pixel, NULL);
  drawables ()[w].background = pixel;
  return 1;
}

int XSetWindowBackgroundPixmap (Display * a0_, Window a1_, Pixmap a2_) { MQ_FWD (XSetWindowBackgroundPixmap, a0_, a0_, a1_, a2_); return 1; }
int XSetWindowBorder (Display * a0_, Window w, unsigned long pixel)
{ MQ_FWD (XSetWindowBorder, a0_, a0_, w, pixel);
  auto it = drawables ().find (w);
  if (it == drawables ().end ()) return 0;
  it->border_pixel = pixel;
  if (MqXWindow *x = MqXWindow::of (it->qw)) x->border_changed ();
  return 1;
}
int XSetWindowBorderWidth (Display *d, Window w, unsigned int width)
{ MQ_FWD (XSetWindowBorderWidth, d, d, w, width);
  XWindowChanges c;
  c.border_width = (int) width;
  return XConfigureWindow (d, w, CWBorderWidth, &c);
}

int XChangeWindowAttributes (Display *d, Window w, unsigned long mask, XSetWindowAttributes *a)
{ MQ_FWD (XChangeWindowAttributes, d, d, w, mask, a);
  if (mask & CWBackPixel) XSetWindowBackground (d, w, a->background_pixel);
  if (mask & CWCursor) XDefineCursor (d, w, a->cursor);
  if (mask & CWBorderPixel) XSetWindowBorder (d, w, a->border_pixel);
  if (mask & CWEventMask) XSelectInput (d, w, a->event_mask);
  return 1;
}

Status XGetWindowAttributes (Display * a0_, Window w, XWindowAttributes *a)
{ MQ_FWD (XGetWindowAttributes, a0_, a0_, w, a);
  memset (a, 0, sizeof (*a));
  QWidget *qw = window_widget (w);
  a->depth = 24;
  a->visual = &s_visual;
  a->root = ROOT_WINDOW;
  a->colormap = DEFAULT_COLORMAP;
  a->screen = &s_screen;
  a->c_class = InputOutput;
  a->bit_gravity = NorthWestGravity;
  if (w == ROOT_WINDOW) { a->width = s_screen.width; a->height = s_screen.height; a->map_state = IsViewable; return 1; }
  if (!qw) return 0;
  int b = border_of (w);
  a->x = qw->x () - b; a->y = qw->y () - b; a->width = qw->width (); a->height = qw->height ();
  a->border_width = b;
  a->map_state = qw->isVisible () ? IsViewable : IsUnmapped;
  /* what the program selected (XView adds PropertyChangeMask to this and
   * sets it back: a 0 here would take its key events away) */
  auto it = drawables ().constFind (w);
  if (it != drawables ().constEnd ()) a->your_event_mask = a->all_event_masks = it->event_mask;
  return 1;
}

Status XGetGeometry (Display * a0_, Drawable d, Window *root, int *x, int *y, unsigned int *w, unsigned int *h, unsigned int *bw, unsigned int *depth)
{ MQ_FWD (XGetGeometry, a0_, a0_, d, root, x, y, w, h, bw, depth);
  if (root) *root = ROOT_WINDOW;
  if (bw) *bw = (unsigned) border_of (d);
  auto it = drawables ().constFind (d);
  int dx = 0, dy = 0, dw = 1, dh = 1, dd = 24;
  if (d == ROOT_WINDOW) { dw = s_screen.width; dh = s_screen.height; }
  else if (it != drawables ().constEnd ()) {
    if (it->pixmap) { dw = it->image.width (); dh = it->image.height (); dd = it->depth; }
    else if (QWidget *qw = window_widget (d)) { dx = qw->x () - border_of (d); dy = qw->y () - border_of (d); dw = qw->width (); dh = qw->height (); }
  } else return 0;
  if (x) *x = dx; if (y) *y = dy; if (w) *w = dw; if (h) *h = dh; if (depth) *depth = dd;
  return 1;
}

Bool XTranslateCoordinates (Display * a0_, Window src, Window dst, int sx, int sy, int *dx, int *dy, Window *child)
{ MQ_FWD (XTranslateCoordinates, a0_, a0_, src, dst, sx, sy, dx, dy, child);
  QWidget *a = window_widget (src), *b = window_widget (dst);
  QPoint g = a ? a->mapToGlobal (QPoint (sx, sy)) : QPoint (sx, sy);
  QPoint r = b ? b->mapFromGlobal (g) : g;
  if (dx) *dx = r.x ();
  if (dy) *dy = r.y ();
  if (child) *child = None;
  return True;
}

Bool XQueryPointer (Display * a0_, Window w, Window *root, Window *child, int *rx, int *ry, int *wx, int *wy, unsigned int *mask)
{ MQ_FWD (XQueryPointer, a0_, a0_, w, root, child, rx, ry, wx, wy, mask);
  QPoint g = QCursor::pos ();
  QWidget *qw = window_widget (w);
  QPoint l = qw ? qw->mapFromGlobal (g) : g;
  if (root) *root = ROOT_WINDOW;
  if (child) *child = None;
  if (rx) *rx = g.x (); if (ry) *ry = g.y (); if (wx) *wx = l.x (); if (wy) *wy = l.y ();
  if (mask) {
    unsigned m = 0;
    Qt::MouseButtons b = QGuiApplication::mouseButtons ();
    Qt::KeyboardModifiers k = QGuiApplication::keyboardModifiers ();
    if (b & Qt::LeftButton) m |= Button1Mask;
    if (b & Qt::MiddleButton) m |= Button2Mask;
    if (b & Qt::RightButton) m |= Button3Mask;
    if (k & Qt::ShiftModifier) m |= ShiftMask;
    if (k & Qt::ControlModifier) m |= ControlMask;
    *mask = m;
  }
  return True;
}

int XWarpPointer (Display * a0_, Window a1_, Window dst, int a3_, int a4_, unsigned int a5_, unsigned int a6_, int x, int y)
{ MQ_FWD (XWarpPointer, a0_, a0_, a1_, dst, a3_, a4_, a5_, a6_, x, y);
  QWidget *qw = window_widget (dst);
  QCursor::setPos (qw ? qw->mapToGlobal (QPoint (x, y)) : QPoint (x, y));
  return 1;
}

int XGrabPointer (Display * a0_, Window a1_, Bool a2_, unsigned int a3_, int a4_, int a5_, Window a6_, Cursor a7_, Time a8_) { MQ_FWD (XGrabPointer, a0_, a0_, a1_, a2_, a3_, a4_, a5_, a6_, a7_, a8_); return GrabSuccess; }
int XUngrabPointer (Display * a0_, Time a1_) { MQ_FWD (XUngrabPointer, a0_, a0_, a1_); return 1; }
int XGrabKey (Display * a0_, int code, unsigned int mods, Window w, Bool owner, int pm, int km)
{ MQ_FWD (XGrabKey, a0_, a0_, code, mods, w, owner, pm, km);
  ungrab (key_grabs (), w, code, mods);
  key_grabs ().append ({ w, (unsigned) code, mods, KeyPressMask | KeyReleaseMask, (bool) owner });
  return 1;
}
int XUngrabKey (Display * a0_, int code, unsigned int mods, Window w)
{ MQ_FWD (XUngrabKey, a0_, a0_, code, mods, w); ungrab (key_grabs (), w, code, mods); return 1; }
int XGrabButton (Display * a0_, unsigned int button, unsigned int mods, Window w, Bool owner, unsigned int mask, int pm, int km, Window confine, Cursor cursor)
{ MQ_FWD (XGrabButton, a0_, a0_, button, mods, w, owner, mask, pm, km, confine, cursor);
  ungrab (button_grabs (), w, button, mods);
  button_grabs ().append ({ w, button, mods, (long) mask, (bool) owner });
  return 1;
}
int XUngrabButton (Display * a0_, unsigned int button, unsigned int mods, Window w)
{ MQ_FWD (XUngrabButton, a0_, a0_, button, mods, w); ungrab (button_grabs (), w, button, mods); return 1; }
int XGrabKeyboard (Display * a0_, Window a1_, Bool a2_, int a3_, int a4_, Time a5_) { MQ_FWD (XGrabKeyboard, a0_, a0_, a1_, a2_, a3_, a4_, a5_); return GrabSuccess; }
int XUngrabKeyboard (Display * a0_, Time a1_) { MQ_FWD (XUngrabKeyboard, a0_, a0_, a1_); return 1; }
int XGrabServer (Display * a0_) { MQ_FWD (XGrabServer, a0_, a0_); return 1; }
int XUngrabServer (Display * a0_) { MQ_FWD (XUngrabServer, a0_, a0_); return 1; }
int XSetInputFocus (Display * a0_, Window w, int a2_, Time a3_) { MQ_FWD (XSetInputFocus, a0_, a0_, w, a2_, a3_); if (QWidget *qw = window_widget (w)) qw->setFocus (); return 1; }
int XSelectInput (Display * a0_, Window w, long mask)
{ MQ_FWD (XSelectInput, a0_, a0_, w, mask);
  auto it = drawables ().find (w);
  if (it != drawables ().end () && !it->widget && MqXWindow::of (it->qw)) { it->event_mask = mask; return 1; }
  if (QWidget *qw = window_widget (w)) qw->setMouseTracking (mask & PointerMotionMask);
  return 1;
}

int XStoreName (Display * a0_, Window w, _Xconst char *name)
{ MQ_FWD (XStoreName, a0_, a0_, w, name);
  if (QWidget *qw = window_widget (w)) qw->window ()->setWindowTitle (mq_mb_decode (name));
  return 1;
}

Status XFetchName (Display * a0_, Window w, char **name)
{ MQ_FWD (XFetchName, a0_, a0_, w, name);
  QWidget *qw = window_widget (w);
  *name = qw ? strdup (mq_mb_encode (qw->window ()->windowTitle ()).constData ()) : nullptr;
  return qw != nullptr;
}

int XSetIconName (Display * a0_, Window w, _Xconst char *name)
{ MQ_FWD (XSetIconName, a0_, a0_, w, name);
  if (name) XChangeProperty (a0_, w, XA_WM_ICON_NAME, XA_STRING, 8, PropModeReplace, (const unsigned char *) name, (int) strlen (name));
  return 1;
}
Status XSetWMProtocols (Display * a0_, Window w, Atom *protocols, int n)
{ MQ_FWD (XSetWMProtocols, a0_, a0_, w, protocols, n);
  auto it = drawables ().find (w);
  if (it == drawables ().end ()) return 1;
  it->delete_protocol = it->take_focus_protocol = false;
  Atom del = XInternAtom (a0_, "WM_DELETE_WINDOW", False);
  Atom take = XInternAtom (a0_, "WM_TAKE_FOCUS", False);
  for (int i = 0; i < n; i++) {
    if (protocols[i] == del) it->delete_protocol = true;
    if (protocols[i] == take) it->take_focus_protocol = true;
  }
  return 1;
}
int XSetTransientForHint (Display * a0_, Window w, Window owner)
{ MQ_FWD (XSetTransientForHint, a0_, a0_, w, owner);
  long v = (long) owner;
  XChangeProperty (a0_, w, XA_WM_TRANSIENT_FOR, XA_WINDOW, 32, PropModeReplace, (const unsigned char *) &v, 1);
  return 1;
}
void XSetWMNormalHints (Display * a0_, Window a1_, XSizeHints * a2_)
{ MQ_FWD (XSetWMNormalHints, a0_, a0_, a1_, a2_);
  if (a2_ && drawables ().contains (a1_)) drawables ()[a1_].normal_hints = *a2_;
}

/* the window's size hints: as set, else what Xt sets for a shell (its size) */
Status XGetWMNormalHints (Display * a0_, Window w, XSizeHints *hints, long *supplied)
{ MQ_FWD (XGetWMNormalHints, a0_, a0_, w, hints, supplied);
  auto it = drawables ().find (w);
  if (it == drawables ().end () || !hints) return 0;
  *hints = it->normal_hints;
  if (!hints->flags)
    if (QWidget *qw = window_widget (w)) {
      hints->flags = PSize | PPosition;
      hints->x = qw->x (); hints->y = qw->y (); hints->width = qw->width (); hints->height = qw->height ();
    }
  if (supplied) *supplied = PAllHints;
  return 1;
}
int XSetNormalHints (Display * a0_, Window a1_, XSizeHints * a2_) { MQ_FWD (XSetNormalHints, a0_, a0_, a1_, a2_); XSetWMNormalHints (a0_, a1_, a2_); return 1; }
int XSetWMHints (Display * a0_, Window a1_, XWMHints * a2_)
{ MQ_FWD (XSetWMHints, a0_, a0_, a1_, a2_);
  if (a2_ && drawables ().contains (a1_)) drawables ()[a1_].wm_hints = *a2_;
  return 1;
}

/* as set, else what Xt sets for a shell: input and the normal state.
 * Programs change one field and set them back. */
XWMHints *XGetWMHints (Display * a0_, Window w)
{ MQ_FWD (XGetWMHints, a0_, a0_, w);
  auto it = drawables ().find (w);
  if (it == drawables ().end ()) return nullptr;
  auto *h = (XWMHints *) calloc (1, sizeof (XWMHints));
  *h = it->wm_hints;
  if (!h->flags) { h->flags = InputHint | StateHint; h->input = True; h->initial_state = NormalState; }
  return h;
}

/* WM_COMMAND: the arguments, each ending in a NUL */
int XSetCommand (Display * a0_, Window w, char **argv, int argc)
{ MQ_FWD (XSetCommand, a0_, a0_, w, argv, argc);
  QByteArray v;
  for (int i = 0; i < argc; i++) { v += argv[i] ? argv[i] : ""; v += '\0'; }
  XChangeProperty (a0_, w, XA_WM_COMMAND, XA_STRING, 8, PropModeReplace, (const unsigned char *) v.constData (), (int) v.size ());
  return 1;
}

Status XGetCommand (Display *d, Window w, char ***argv, int *argc)
{ MQ_FWD (XGetCommand, d, d, w, argv, argc);
  XTextProperty tp;
  if (!XGetTextProperty (d, w, &tp, XA_WM_COMMAND)) return 0;
  QList<QByteArray> args = QByteArray ((const char *) tp.value, (int) tp.nitems).split ('\0');
  if (!args.isEmpty () && args.last ().isEmpty ()) args.removeLast ();
  XFree (tp.value);
  char **v = (char **) calloc (args.size () + 1, sizeof (char *));
  for (int i = 0; i < args.size (); i++) v[i] = strdup (args[i].constData ());
  *argv = v;
  *argc = (int) args.size ();
  return 1;
}

Atom *XListProperties (Display * a0_, Window w, int *n)
{ MQ_FWD (XListProperties, a0_, a0_, w, n);
  auto it = drawables ().find (w);
  QList<Atom> l = it == drawables ().end () ? QList<Atom> () : it->props.keys ();
  if (n) *n = l.size ();
  if (l.isEmpty ()) return nullptr;
  auto *a = (Atom *) malloc (l.size () * sizeof (Atom));
  for (int i = 0; i < l.size (); i++) a[i] = l[i];
  return a;
}

/* the window tree follows the widget tree: a shell's window is a child of
 * the root window, other windows of their nearest ancestor with a window */
Status XQueryTree (Display * a0_, Window w, Window *root, Window *parent, Window **children, unsigned int *n)
{ MQ_FWD (XQueryTree, a0_, a0_, w, root, parent, children, n);
  if (root) *root = ROOT_WINDOW;
  if (parent) *parent = None;
  QList<Window> kids;
  if (w == ROOT_WINDOW) {
    for (auto it = drawables ().cbegin (); it != drawables ().cend (); ++it)
      if (it->widget && (R (it->widget)->klass->kind & K_SHELL)) kids << it.key ();
  } else {
    auto it = drawables ().constFind (w);
    if (it == drawables ().constEnd ()) return 0;
    Widget wd = it->widget;
    if (parent) {
      *parent = ROOT_WINDOW;
      if (wd && !(R (wd)->klass->kind & K_SHELL))
        for (Widget a = R (wd)->parent; a; a = R (a)->parent)
          if (R (a)->window && R (a)->window != w) { *parent = R (a)->window; break; }
    }
    if (wd)
      for (Widget c : R (wd)->children + R (wd)->popups)
        if (R (c)->window && R (c)->window != w) kids << R (c)->window;
  }
  if (n) *n = kids.size ();
  if (children) {
    *children = kids.isEmpty () ? nullptr : (Window *) malloc (kids.size () * sizeof (Window));
    for (int i = 0; i < kids.size (); i++) (*children)[i] = kids[i];
  }
  return 1;
}

/* one locale, handled by Qt */
Bool XSupportsLocale (void) { return True; }
char *XSetLocaleModifiers (_Xconst char *) { return (char *) ""; }
XSizeHints *XAllocSizeHints (void) { return (XSizeHints *) calloc (1, sizeof (XSizeHints)); }
XWMHints *XAllocWMHints (void) { return (XWMHints *) calloc (1, sizeof (XWMHints)); }
XClassHint *XAllocClassHint (void) { return (XClassHint *) calloc (1, sizeof (XClassHint)); }
static QHash<Window, QPair<QByteArray, QByteArray>> &class_hints ()
{
  static QHash<Window, QPair<QByteArray, QByteArray>> &h = *new QHash<Window, QPair<QByteArray, QByteArray>>;   /* outlives the program's static objects */
  return h;
}

int XSetClassHint (Display * a0_, Window w, XClassHint *hint)
{ MQ_FWD (XSetClassHint, a0_, a0_, w, hint);
  if (hint) class_hints ().insert (w, qMakePair (QByteArray (hint->res_name ? hint->res_name : ""), QByteArray (hint->res_class ? hint->res_class : "")));
  return 1;
}

/* everything a window manager reads, in one call (XForms sets its forms'
 * windows up with it) */
void XSetWMProperties (Display *d, Window w, XTextProperty *window_name, XTextProperty *icon_name, char **argv, int argc,
                       XSizeHints *normal_hints, XWMHints *wm_hints, XClassHint *class_hints)
{ MQ_FWD (XSetWMProperties, d, d, w, window_name, icon_name, argv, argc, normal_hints, wm_hints, class_hints);
  if (window_name) XSetWMName (d, w, window_name);
  if (icon_name) XSetWMIconName (d, w, icon_name);
  if (argv) XSetCommand (d, w, argv, argc);
  if (normal_hints) XSetWMNormalHints (d, w, normal_hints);
  if (wm_hints) XSetWMHints (d, w, wm_hints);
  if (class_hints) XSetClassHint (d, w, class_hints);
}

void XSetWMClientMachine (Display *d, Window w, XTextProperty *tp)
{ MQ_FWD (XSetWMClientMachine, d, d, w, tp);
  if (tp && tp->value) XChangeProperty (d, w, XA_WM_CLIENT_MACHINE, tp->encoding, tp->format, PropModeReplace, tp->value, (int) tp->nitems);
}

/* ---------- the window manager's properties, read back ---------- */
Status XGetTextProperty (Display *d, Window w, XTextProperty *tp, Atom property)
{ MQ_FWD (XGetTextProperty, d, d, w, tp, property);
  Atom type;
  int format;
  unsigned long n, after;
  unsigned char *data = nullptr;
  if (XGetWindowProperty (d, w, property, 0, 1L << 24, False, AnyPropertyType, &type, &format, &n, &after, &data) != Success
      || type == None) {
    tp->value = nullptr; tp->encoding = None; tp->format = 0; tp->nitems = 0;
    return 0;
  }
  tp->value = data; tp->encoding = type; tp->format = format; tp->nitems = n;
  return 1;
}

/* the title: as set as a property, else the window's (XStoreName) */
static Status name_property (Display *d, Window w, XTextProperty *tp, Atom property)
{
  if (XGetTextProperty (d, w, tp, property)) return 1;
  char *name = nullptr;
  if (property != XA_WM_NAME || !XFetchName (d, w, &name) || !name) return 0;
  tp->value = (unsigned char *) name; tp->encoding = XA_STRING; tp->format = 8; tp->nitems = strlen (name);
  return 1;
}
Status XGetWMName (Display *d, Window w, XTextProperty *tp) { MQ_FWD (XGetWMName, d, d, w, tp); return name_property (d, w, tp, XA_WM_NAME); }
Status XGetWMIconName (Display *d, Window w, XTextProperty *tp) { MQ_FWD (XGetWMIconName, d, d, w, tp); return name_property (d, w, tp, XA_WM_ICON_NAME); }
Status XGetIconName (Display *d, Window w, char **name)
{ MQ_FWD (XGetIconName, d, d, w, name);
  XTextProperty tp;
  *name = nullptr;
  if (!XGetTextProperty (d, w, &tp, XA_WM_ICON_NAME)) return 0;
  *name = (char *) malloc (tp.nitems + 1);
  memcpy (*name, tp.value, tp.nitems);
  (*name)[tp.nitems] = 0;
  XFree (tp.value);
  return 1;
}

Status XGetTransientForHint (Display *d, Window w, Window *owner)
{ MQ_FWD (XGetTransientForHint, d, d, w, owner);
  XTextProperty tp;
  if (!XGetTextProperty (d, w, &tp, XA_WM_TRANSIENT_FOR)) return 0;
  *owner = tp.nitems ? (Window) ((long *) tp.value)[0] : None;
  XFree (tp.value);
  return 1;
}

/* size hints in any property: WM_NORMAL_HINTS is the window's own */
void XSetWMSizeHints (Display *d, Window w, XSizeHints *hints, Atom property)
{ MQ_FWD (XSetWMSizeHints, d, d, w, hints, property);
  if (!hints) return;
  if (property == XA_WM_NORMAL_HINTS) { XSetWMNormalHints (d, w, hints); return; }
  if (drawables ().contains (w)) drawables ()[w].size_hints.insert (property, *hints);
}
Status XGetWMSizeHints (Display *d, Window w, XSizeHints *hints, long *supplied, Atom property)
{ MQ_FWD (XGetWMSizeHints, d, d, w, hints, supplied, property);
  if (property == XA_WM_NORMAL_HINTS) return XGetWMNormalHints (d, w, hints, supplied);
  auto it = drawables ().find (w);
  if (it == drawables ().end () || !it->size_hints.contains (property)) return 0;
  *hints = it->size_hints.value (property);
  if (supplied) *supplied = hints->flags;
  return 1;
}
int XSetSizeHints (Display *d, Window w, XSizeHints *hints, Atom property) { MQ_FWD (XSetSizeHints, d, d, w, hints, property); XSetWMSizeHints (d, w, hints, property); return 1; }
Status XGetSizeHints (Display *d, Window w, XSizeHints *hints, Atom property)
{ MQ_FWD (XGetSizeHints, d, d, w, hints, property);
  long supplied;
  return XGetWMSizeHints (d, w, hints, &supplied, property);
}
Status XGetNormalHints (Display *d, Window w, XSizeHints *hints)
{ MQ_FWD (XGetNormalHints, d, d, w, hints);
  long supplied;
  return XGetWMNormalHints (d, w, hints, &supplied);
}
int XSetZoomHints (Display *d, Window w, XSizeHints *hints) { MQ_FWD (XSetZoomHints, d, d, w, hints); XSetWMSizeHints (d, w, hints, XA_WM_ZOOM_HINTS); return 1; }
Status XGetZoomHints (Display *d, Window w, XSizeHints *hints) { MQ_FWD (XGetZoomHints, d, d, w, hints); return XGetSizeHints (d, w, hints, XA_WM_ZOOM_HINTS); }

/* X10-era all-in-one setup */
int XSetStandardProperties (Display *d, Window w, _Xconst char *name, _Xconst char *icon_name, Pixmap icon,
                            char **argv, int argc, XSizeHints *hints)
{ MQ_FWD (XSetStandardProperties, d, d, w, name, icon_name, icon, argv, argc, hints);
  if (name) XStoreName (d, w, name);
  if (icon_name) XSetIconName (d, w, icon_name);
  if (icon != None) {
    XWMHints wm = {};
    if (XWMHints *old = XGetWMHints (d, w)) { wm = *old; XFree (old); }
    wm.flags |= IconPixmapHint;
    wm.icon_pixmap = icon;
    XSetWMHints (d, w, &wm);
  }
  if (argv) XSetCommand (d, w, argv, argc);
  if (hints) XSetNormalHints (d, w, hints);
  return 1;
}

/* the icon sizes a window manager takes (set on the root window; none
 * unless a program sets them) */
static QHash<Window, QList<XIconSize>> &icon_sizes ()
{
  static QHash<Window, QList<XIconSize>> &h = *new QHash<Window, QList<XIconSize>>;   /* outlives the program's static objects */
  return h;
}
int XSetIconSizes (Display *d, Window w, XIconSize *sizes, int n)
{ MQ_FWD (XSetIconSizes, d, d, w, sizes, n);
  QList<XIconSize> l;
  for (int i = 0; i < n; i++) l << sizes[i];
  icon_sizes ().insert (w, l);
  return 1;
}
Status XGetIconSizes (Display *d, Window w, XIconSize **sizes, int *n)
{ MQ_FWD (XGetIconSizes, d, d, w, sizes, n);
  QList<XIconSize> l = icon_sizes ().value (w);
  *sizes = nullptr;
  *n = 0;
  if (l.isEmpty ()) return 0;
  *sizes = (XIconSize *) malloc (l.size () * sizeof (XIconSize));
  memcpy (*sizes, l.constData (), l.size () * sizeof (XIconSize));
  *n = (int) l.size ();
  return 1;
}

/* colormaps: one TrueColor map for everything */
/* WM_COLORMAP_WINDOWS: a property of WINDOW ids, as Xlib keeps it */
Status XSetWMColormapWindows (Display *d, Window w, Window *wins, int n)
{ MQ_FWD (XSetWMColormapWindows, d, d, w, wins, n);
  Atom a = XInternAtom (d, "WM_COLORMAP_WINDOWS", False);
  XChangeProperty (d, w, a, XA_WINDOW, 32, PropModeReplace, (unsigned char *) wins, n);
  return 1;
}
Status XGetWMColormapWindows (Display *d, Window w, Window **wins, int *n)
{ MQ_FWD (XGetWMColormapWindows, d, d, w, wins, n);
  Atom a = XInternAtom (d, "WM_COLORMAP_WINDOWS", True), type;
  int format;
  unsigned long count, after;
  unsigned char *data = nullptr;
  *wins = nullptr; *n = 0;
  if (a == None || XGetWindowProperty (d, w, a, 0, 1000000, False, XA_WINDOW, &type, &format, &count, &after, &data) != Success)
    return 0;
  if (type != XA_WINDOW || format != 32 || !data) { if (data) XFree (data); return 0; }
  *wins = (Window *) data;
  *n = (int) count;
  return 1;
}
/* a top-level window's geometry or stacking: the window manager would
 * carry it out, here Qt does (sibling stacking is left to Qt) */
Status XReconfigureWMWindow (Display *d, Window w, int screen, unsigned int mask, XWindowChanges *c)
{ MQ_FWD (XReconfigureWMWindow, d, d, w, screen, mask, c);
  XConfigureWindow (d, w, mask, c);
  return 1;
}
Status XGetStandardColormap (Display *d, Window w, XStandardColormap *map, Atom property)
{ MQ_FWD (XGetStandardColormap, d, d, w, map, property);
  return 0;   /* no standard colormaps are defined (as on most X servers today) */
}

/* the keyboard: Qt's; these settings are the server's on X, left alone */
int XAutoRepeatOn (Display *d) { MQ_FWD (XAutoRepeatOn, d, d); return 1; }
int XAutoRepeatOff (Display *d) { MQ_FWD (XAutoRepeatOff, d, d); return 1; }
int XChangeKeyboardControl (Display *d, unsigned long mask, XKeyboardControl *c) { MQ_FWD (XChangeKeyboardControl, d, d, mask, c); return 1; }
int XGetKeyboardControl (Display *d, XKeyboardState *s)
{ MQ_FWD (XGetKeyboardControl, d, d, s);
  memset (s, 0, sizeof (*s));
  s->key_click_percent = 0;
  s->bell_percent = 50;
  s->bell_pitch = 400;
  s->bell_duration = 100;
  s->global_auto_repeat = AutoRepeatModeOn;
  memset (s->auto_repeats, 0xff, sizeof s->auto_repeats);
  return 1;
}

/* which keys are down: the modifiers Qt knows of (this server's key codes
 * are keysyms, too large for the 256-key map, except these) */
int XQueryKeymap (Display *d, char keys[32])
{ MQ_FWD (XQueryKeymap, d, d, keys);
  memset (keys, 0, 32);
  return 1;
}

/* a window's class hint: the one set, or for a shell the application's
 * name and class (what Xt sets on real X) */
Status XGetClassHint (Display * a0_, Window w, XClassHint *hint)
{ MQ_FWD (XGetClassHint, a0_, a0_, w, hint);
  if (!hint) return 0;
  auto it = class_hints ().constFind (w);
  QByteArray name, klass;
  if (it != class_hints ().constEnd ()) { name = it->first; klass = it->second; }
  else if (Widget wd = mq_widget_for_window (w); wd && (R (wd)->klass->kind & K_SHELL)) {
    String n = nullptr, c = nullptr;
    XtGetApplicationNameAndClass (XtDisplay (wd), &n, &c);
    name = n ? n : ""; klass = c ? c : "";
  } else return 0;
  hint->res_name = (char *) malloc (name.size () + 1);
  memcpy (hint->res_name, name.constData (), name.size () + 1);
  hint->res_class = (char *) malloc (klass.size () + 1);
  memcpy (hint->res_class, klass.constData (), klass.size () + 1);
  return 1;
}

/* PropertyNotify for a window that selected PropertyChangeMask (XView
 * learns the server time from one: xv_sel_get_last_event_time) */
static void property_notify (Window w, Atom property, int state)
{
  auto it = drawables ().constFind (w);
  if (it == drawables ().constEnd () || !(it->event_mask & PropertyChangeMask)) return;
  XEvent xe;
  memset (&xe, 0, sizeof xe);
  xe.xproperty.type = PropertyNotify;
  xe.xproperty.display = mq_display;
  xe.xproperty.window = w;
  xe.xproperty.atom = property;
  xe.xproperty.state = state;
  /* milliseconds, as the server's time is */
  xe.xproperty.time = (Time) (QDateTime::currentMSecsSinceEpoch () & 0xffffffff);
  mq_queue_xevent (xe);
  mq_wake_connection ();
}

int XChangeProperty (Display * a0_, Window w, Atom property, Atom a3_, int format, int mode, _Xconst unsigned char *data, int n)
{ MQ_FWD (XChangeProperty, a0_, a0_, w, property, a3_, format, mode, data, n);
  if (format != 8 && format != 16 && format != 32) return 1;   /* BadValue */
  int bytes = n * (format == 32 ? sizeof (long) : format == 16 ? sizeof (short) : 1);
  XProp &v = drawables ()[w].props[property];
  if (mode != PropModeReplace && !v.data.isEmpty () && (v.type != a3_ || v.format != format)) return 1;   /* BadMatch */
  v.type = a3_;
  v.format = format;
  if (mode == PropModeReplace) v.data = QByteArray ((const char *) data, bytes);
  else if (mode == PropModeAppend) v.data.append ((const char *) data, bytes);
  else v.data.prepend ((const char *) data, bytes);
  /* WM_PROTOCOLS set as a property (XView) works as XSetWMProtocols does */
  if (format == 32 && property == XInternAtom (a0_, "WM_PROTOCOLS", False)) {
    DrawableRec &r = drawables ()[w];
    Atom del = XInternAtom (a0_, "WM_DELETE_WINDOW", False);
    Atom take = XInternAtom (a0_, "WM_TAKE_FOCUS", False);
    const long *atoms = (const long *) v.data.constData ();
    r.delete_protocol = r.take_focus_protocol = false;
    for (int i = 0; i < (int) (v.data.size () / sizeof (long)); i++) {
      if ((Atom) atoms[i] == del) r.delete_protocol = true;
      if ((Atom) atoms[i] == take) r.take_focus_protocol = true;
    }
  }
  property_notify (w, property, PropertyNewValue);
  return 1;
}

int XGetWindowProperty (Display * a0_, Window w, Atom property, long a3_, long a4_, Bool del, Atom a6_, Atom *actual_type, int *actual_format, unsigned long *nitems, unsigned long *bytes_after, unsigned char **prop)
{ MQ_FWD (XGetWindowProperty, a0_, a0_, w, property, a3_, a4_, del, a6_, actual_type, actual_format, nitems, bytes_after, prop);
  auto it = drawables ().find (w);
  *actual_type = None; *actual_format = 0; *nitems = 0; *bytes_after = 0; *prop = nullptr;
  if (it == drawables ().end () || !it->props.contains (property)) return Success;
  const XProp &v = it->props[property];
  *actual_type = v.type;
  *actual_format = v.format;
  int unit = v.format == 32 ? sizeof (long) : v.format == 16 ? sizeof (short) : 1;   /* in memory */
  long wire = v.format / 8;                                                          /* in the protocol */
  long total = v.data.size () / unit;
  /* another type was asked for: only the type, format and length */
  if (a6_ != AnyPropertyType && a6_ != v.type) { *bytes_after = total * wire; return Success; }
  long first = a3_ * 4 / wire;                 /* offset and length count 32-bit units */
  if (a3_ < 0 || first > total) return BadValue;
  long count = qMin (total - first, qMax (0L, a4_) * 4 / wire);
  *nitems = count;
  *bytes_after = (total - first - count) * wire;
  *prop = (unsigned char *) malloc (count * unit + 1);
  memcpy (*prop, v.data.constData () + first * unit, count * unit);
  (*prop)[count * unit] = 0;
  if (del && *bytes_after == 0) { it->props.remove (property); property_notify (w, property, PropertyDelete); }
  return Success;
}

int XDeleteProperty (Display * a0_, Window w, Atom property)
{ MQ_FWD (XDeleteProperty, a0_, a0_, w, property);
  if (drawables ()[w].props.remove (property)) property_notify (w, property, PropertyDelete);
  return 1;
}
/* an event a program sends goes into the queue like the server's (XForms
 * and Xlib programs wake themselves, or their windows, with these) */
Status XSendEvent (Display * a0_, Window w, Bool, long, XEvent *e)
{ MQ_FWD (XSendEvent, a0_, a0_, w, False, 0, e);
  if (!e) return 0;
  XEvent copy = *e;
  copy.xany.send_event = True;
  copy.xany.display = mq_display;
  if (w != PointerWindow && w != InputFocus) copy.xany.window = w;
  mq_queue_xevent (copy);
  mq_wake_connection ();
  return 1;
}

/* ---------- the event queue ----------
 * Events reach the queue while Qt processes its own; a program reading
 * them lets Qt run first. Programs that wait in select() on the
 * connection (XForms) get a descriptor that becomes readable when Qt has
 * something to do: see mq_wake_connection below. */
static void run_qt () { mq_ensure_app (); mq_connection_idle (false); MqQtRun r; QCoreApplication::processEvents (QEventLoop::AllEvents); }

/* the first queued event that matches, taken out of the queue */
static bool take_event (XEvent *out, const std::function<bool (const XEvent &)> &match)
{
  MqEventQueue &q = mq_event_queue ();
  for (int i = 0; i < q.size (); i++)
    if (match (q[i])) { *out = q.takeAt (i); return true; }
  return false;
}

static bool check_event (XEvent *out, const std::function<bool (const XEvent &)> &match)
{
  if (take_event (out, match)) return true;
  run_qt ();
  if (take_event (out, match)) return true;
  /* like XPending: found nothing, so the program may wait next. Running
   * Qt ended the watch on the connection; FOX looks for events this way
   * (merging exposes) between XEventsQueued and its select(), which then
   * slept for good with nothing watching */
  if (mq_event_queue ().isEmpty ()) mq_connection_idle (true);
  return false;
}

/* waits (XIfEvent, XWindowEvent, XMaskEvent) */
static void wait_event (XEvent *out, const std::function<bool (const XEvent &)> &match)
{
  mq_ensure_app ();
  mq_connection_idle (false);
  MqQtRun r;
  while (!take_event (out, match)) QCoreApplication::processEvents (QEventLoop::WaitForMoreEvents);
}

int XConnectionNumber (Display * a0_) { MQ_FWD (XConnectionNumber, a0_, a0_); return mq_connection_fd (); }
int XSync (Display * a0_, Bool discard)
{ MQ_FWD (XSync, a0_, a0_, discard);
  run_qt ();
  if (discard) mq_event_queue ().clear ();
  /* like XPending: an empty queue means the program may wait next (XView
   * pings with XSync after XPending found nothing) */
  if (mq_event_queue ().isEmpty ()) mq_connection_idle (true);
  return 0;
}
int XPending (Display * a0_)
{ MQ_FWD (XPending, a0_, a0_);
  run_qt ();
  int n = mq_event_queue ().size ();
  if (!n) mq_connection_idle (true);
  return n;
}
/* QLength() as a function: what is queued already */
int XQLength (Display * a0_)
{ MQ_FWD (XQLength, a0_, a0_);
  return mq_event_queue ().size ();
}
int XEventsQueued (Display * a0_, int mode)
{ MQ_FWD (XEventsQueued, a0_, a0_, mode);
  if (mode != QueuedAlready) run_qt ();
  int n = mq_event_queue ().size ();
  if (!n) mq_connection_idle (true);
  return n;
}

Bool XCheckWindowEvent (Display * a0_, Window w, long mask, XEvent *e)
{ MQ_FWD (XCheckWindowEvent, a0_, a0_, w, mask, e);
  return check_event (e, [=] (const XEvent &x) { return x.xany.window == w && (mq_event_mask_for (&x) & mask); });
}
Bool XCheckMaskEvent (Display * a0_, long mask, XEvent *e)
{ MQ_FWD (XCheckMaskEvent, a0_, a0_, mask, e);
  return check_event (e, [=] (const XEvent &x) { return (mq_event_mask_for (&x) & mask) != 0; });
}
Bool XCheckTypedEvent (Display * a0_, int type, XEvent *e)
{ MQ_FWD (XCheckTypedEvent, a0_, a0_, type, e);
  return check_event (e, [=] (const XEvent &x) { return x.type == type; });
}
Bool XCheckTypedWindowEvent (Display * a0_, Window w, int type, XEvent *e)
{ MQ_FWD (XCheckTypedWindowEvent, a0_, a0_, w, type, e);
  return check_event (e, [=] (const XEvent &x) { return x.type == type && x.xany.window == w; });
}
Bool XCheckIfEvent (Display *d, XEvent *e, Bool (*pred) (Display *, XEvent *, XPointer), XPointer arg)
{ MQ_FWD (XCheckIfEvent, d, d, e, pred, arg);
  return check_event (e, [=] (const XEvent &x) { XEvent c = x; return pred (d, &c, arg) != False; });
}
int XIfEvent (Display *d, XEvent *e, Bool (*pred) (Display *, XEvent *, XPointer), XPointer arg)
{ MQ_FWD (XIfEvent, d, d, e, pred, arg);
  wait_event (e, [=] (const XEvent &x) { XEvent c = x; return pred (d, &c, arg) != False; });
  return 1;
}
int XPeekIfEvent (Display *d, XEvent *e, Bool (*pred) (Display *, XEvent *, XPointer), XPointer arg)
{ MQ_FWD (XPeekIfEvent, d, d, e, pred, arg);
  wait_event (e, [=] (const XEvent &x) { XEvent c = x; return pred (d, &c, arg) != False; });
  mq_event_queue ().prepend (*e);
  return 1;
}
int XWindowEvent (Display *d, Window w, long mask, XEvent *e)
{ MQ_FWD (XWindowEvent, d, d, w, mask, e);
  wait_event (e, [=] (const XEvent &x) { return x.xany.window == w && (mq_event_mask_for (&x) & mask); });
  return 1;
}
int XMaskEvent (Display *d, long mask, XEvent *e)
{ MQ_FWD (XMaskEvent, d, d, mask, e);
  wait_event (e, [=] (const XEvent &x) { return (mq_event_mask_for (&x) & mask) != 0; });
  return 1;
}
int XNextEvent (Display * a0_, XEvent *e) { MQ_FWD (XNextEvent, a0_, a0_, e); mq_connection_idle (false); XtAppNextEvent (mq_app, e); return 0; }
int XPeekEvent (Display * a0_, XEvent *e) { MQ_FWD (XPeekEvent, a0_, a0_, e); mq_connection_idle (false); XtAppPeekEvent (mq_app, e); return 0; }
int XPutBackEvent (Display * a0_, XEvent *e) { MQ_FWD (XPutBackEvent, a0_, a0_, e); mq_event_queue ().prepend (*e); mq_wake_connection (); return 0; }

/* ---------- cursors ---------- */
Cursor XCreateFontCursor (Display * a0_, unsigned int shape)
{ MQ_FWD (XCreateFontCursor, a0_, a0_, shape);
  switch (shape) {
  case XC_watch: return 1 + Qt::WaitCursor;
  case XC_crosshair: case XC_cross: case XC_tcross: case XC_crosshair + 1: return 1 + Qt::CrossCursor;
  case XC_xterm: return 1 + Qt::IBeamCursor;
  case XC_hand1: case XC_hand2: return 1 + Qt::PointingHandCursor;
  case XC_fleur: return 1 + Qt::SizeAllCursor;
  case XC_sb_h_double_arrow: return 1 + Qt::SizeHorCursor;
  case XC_sb_v_double_arrow: return 1 + Qt::SizeVerCursor;
  case XC_question_arrow: return 1 + Qt::WhatsThisCursor;
  default: return 1 + Qt::ArrowCursor;
  }
}

/* a cursor from two bitmaps: source (1: foreground, 0: background) and
 * mask (1: drawn); hot spot at (hx, hy) of the source */
static Cursor make_cursor (const QImage &src, const QImage &mask, const XColor *fg, const XColor *bg, int hx, int hy)
{
  if (src.isNull ()) return 1 + Qt::ArrowCursor;
  QImage img (src.size (), QImage::Format_ARGB32);
  QRgb f = fg ? qRgb (fg->red >> 8, fg->green >> 8, fg->blue >> 8) : qRgb (0, 0, 0);
  QRgb b = bg ? qRgb (bg->red >> 8, bg->green >> 8, bg->blue >> 8) : qRgb (255, 255, 255);
  for (int y = 0; y < img.height (); y++)
    for (int x = 0; x < img.width (); x++) {
      bool on = mask.isNull () || (x < mask.width () && y < mask.height () && mask.pixelIndex (x, y));
      img.setPixel (x, y, !on ? 0 : src.pixelIndex (x, y) ? f : b);
    }
  Cursor id = alloc_id ();
  custom_cursors ().insert (id, QCursor (QPixmap::fromImage (img), hx, hy));
  return id;
}

static QImage depth1_bits (Pixmap p)   /* a bitmap as Format_Mono (1: set) */
{
  if (!p || p == None || !drawables ().contains (p)) return QImage ();
  QImage m = mq_set_bits (drawables ().value (p).image).toImage ().convertToFormat (QImage::Format_Mono);
  /* mq_set_bits: set bits are color1 (black) in the QBitmap */
  QImage out (m.size (), QImage::Format_Mono);
  out.setColor (0, 0); out.setColor (1, 1);
  for (int y = 0; y < m.height (); y++)
    for (int x = 0; x < m.width (); x++) out.setPixel (x, y, qGray (m.pixel (x, y)) < 128 ? 1 : 0);
  return out;
}

Cursor XCreatePixmapCursor (Display * a0_, Pixmap src, Pixmap mask, XColor *fg, XColor *bg, unsigned int hx, unsigned int hy)
{ MQ_FWD (XCreatePixmapCursor, a0_, a0_, src, mask, fg, bg, hx, hy);
  return make_cursor (depth1_bits (src), depth1_bits (mask), fg, bg, (int) hx, (int) hy);
}

/* glyphs of a (BDF) font: the source character's origin is the hot spot */
Cursor XCreateGlyphCursor (Display * a0_, Font sfont, Font mfont, unsigned int sc, unsigned int mc, XColor _Xconst *fg, XColor _Xconst *bg)
{ MQ_FWD (XCreateGlyphCursor, a0_, a0_, sfont, mfont, sc, mc, fg, bg);
  MqBdfFont *sf = bdf_for (sfont), *mf = mfont ? bdf_for (mfont) : nullptr;
  const MqBdfGlyph *s = sf ? mq_bdf_glyph (sf, (int) sc) : nullptr;
  if (!s) return 1 + Qt::ArrowCursor;
  const MqBdfGlyph *m = mf ? mq_bdf_glyph (mf, (int) mc) : nullptr;
  /* both on the source's bounding box */
  QImage src = s->bits, msk;
  if (m) {
    msk = QImage (src.size (), QImage::Format_Mono);
    msk.setColor (0, 0); msk.setColor (1, 1);
    msk.fill (0);
    for (int y = 0; y < m->h; y++)
      for (int x = 0; x < m->w; x++) {
        int tx = x + m->xoff - s->xoff, ty = y + (s->h + s->yoff) - (m->h + m->yoff);
        if (tx >= 0 && ty >= 0 && tx < msk.width () && ty < msk.height () && m->bits.pixelIndex (x, y)) msk.setPixel (tx, ty, 1);
      }
  }
  return make_cursor (src, msk, fg, bg, -s->xoff, s->h + s->yoff);
}
int XFreeCursor (Display * a0_, Cursor a1_) { MQ_FWD (XFreeCursor, a0_, a0_, a1_); return 1; }

int XDefineCursor (Display * a0_, Window w, Cursor c)
{ MQ_FWD (XDefineCursor, a0_, a0_, w, c);
  if (QWidget *qw = window_widget (w)) {
    if (c) qw->setCursor (cursor_for (c)); else qw->unsetCursor ();
  }
  return 1;
}

int XUndefineCursor (Display * a0_, Window w) { MQ_FWD (XUndefineCursor, a0_, a0_, w); if (QWidget *qw = window_widget (w)) qw->unsetCursor (); return 1; }

/* ---------- colours ---------- */
Colormap XCreateColormap (Display * a0_, Window a1_, Visual * a2_, int a3_) { MQ_FWD (XCreateColormap, a0_, a0_, a1_, a2_, a3_); return alloc_id (); }
int XFreeColormap (Display * a0_, Colormap a1_) { MQ_FWD (XFreeColormap, a0_, a0_, a1_); return 1; }
Colormap XCopyColormapAndFree (Display * a0_, Colormap a1_) { MQ_FWD (XCopyColormapAndFree, a0_, a0_, a1_); return alloc_id (); }
int XInstallColormap (Display * a0_, Colormap a1_) { MQ_FWD (XInstallColormap, a0_, a0_, a1_); return 1; }
int XSetWindowColormap (Display * a0_, Window a1_, Colormap a2_) { MQ_FWD (XSetWindowColormap, a0_, a0_, a1_, a2_); return 1; }

Status XParseColor (Display * a0_, Colormap a1_, _Xconst char *spec, XColor *def)
{ MQ_FWD (XParseColor, a0_, a0_, a1_, spec, def);
  QColor c;
  if (!parse_color (spec, &c)) return 0;
  def->red = c.red () * 257;
  def->green = c.green () * 257;
  def->blue = c.blue () * 257;
  def->flags = DoRed | DoGreen | DoBlue;
  def->pixel = mq_pixel (c);
  return 1;
}

Status XAllocColor (Display * a0_, Colormap a1_, XColor *def)
{ MQ_FWD (XAllocColor, a0_, a0_, a1_, def);
  def->pixel = ((unsigned long) (def->red >> 8) << 16) | ((def->green >> 8) << 8) | (def->blue >> 8);
  def->red = (def->red >> 8) * 257;
  def->green = (def->green >> 8) * 257;
  def->blue = (def->blue >> 8) * 257;
  return 1;
}

Status XLookupColor (Display *d, Colormap cm, _Xconst char *name, XColor *exact, XColor *screen)
{ MQ_FWD (XLookupColor, d, d, cm, name, exact, screen);
  if (!XParseColor (d, cm, name, exact)) return 0;
  *screen = *exact;
  return 1;
}

Status XAllocNamedColor (Display *d, Colormap cm, _Xconst char *name, XColor *screen, XColor *exact)
{ MQ_FWD (XAllocNamedColor, d, d, cm, name, screen, exact);
  if (!XLookupColor (d, cm, name, exact, screen)) return 0;
  return XAllocColor (d, cm, screen);
}

int XQueryColor (Display * a0_, Colormap a1_, XColor *def)
{ MQ_FWD (XQueryColor, a0_, a0_, a1_, def);
  QColor c = mq_color (def->pixel);
  def->red = c.red () * 257;
  def->green = c.green () * 257;
  def->blue = c.blue () * 257;
  def->flags = DoRed | DoGreen | DoBlue;
  return 1;
}

int XQueryColors (Display *d, Colormap cm, XColor *defs, int n) { MQ_FWD (XQueryColors, d, d, cm, defs, n); for (int i = 0; i < n; i++) XQueryColor (d, cm, &defs[i]); return 1; }
int XFreeColors (Display * a0_, Colormap a1_, unsigned long * a2_, int a3_, unsigned long a4_) { MQ_FWD (XFreeColors, a0_, a0_, a1_, a2_, a3_, a4_); return 1; }
Status XAllocColorCells (Display * a0_, Colormap a1_, Bool a2_, unsigned long * a3_, unsigned int a4_, unsigned long * a5_, unsigned int a6_) { MQ_FWD (XAllocColorCells, a0_, a0_, a1_, a2_, a3_, a4_, a5_, a6_); return 0; }
int XStoreColor (Display * a0_, Colormap a1_, XColor * a2_) { MQ_FWD (XStoreColor, a0_, a0_, a1_, a2_); return 1; }
int XStoreColors (Display * a0_, Colormap a1_, XColor * a2_, int a3_) { MQ_FWD (XStoreColors, a0_, a0_, a1_, a2_, a3_); return 1; }
int XStoreNamedColor (Display * a0_, Colormap a1_, _Xconst char * a2_, unsigned long a3_, int a4_) { MQ_FWD (XStoreNamedColor, a0_, a0_, a1_, a2_, a3_, a4_); return 1; }

/* ---------- GC ---------- */
static void gc_apply (GC gc, unsigned long mask, XGCValues *v)
{
  if (!v) return;
#define F(bit, field) if (mask & bit) gc->v.field = v->field;
  F (GCFunction, function) F (GCPlaneMask, plane_mask) F (GCForeground, foreground) F (GCBackground, background)
  F (GCLineWidth, line_width) F (GCLineStyle, line_style) F (GCCapStyle, cap_style) F (GCJoinStyle, join_style)
  F (GCFillStyle, fill_style) F (GCFillRule, fill_rule) F (GCTile, tile) F (GCStipple, stipple)
  F (GCTileStipXOrigin, ts_x_origin) F (GCTileStipYOrigin, ts_y_origin) F (GCFont, font)
  F (GCSubwindowMode, subwindow_mode) F (GCGraphicsExposures, graphics_exposures) F (GCClipXOrigin, clip_x_origin)
  F (GCClipYOrigin, clip_y_origin) F (GCDashOffset, dash_offset) F (GCArcMode, arc_mode)
#undef F
  if (mask & GCClipMask) { gc->v.clip_mask = v->clip_mask; gc->has_clip_rects = false; }
  if (mask & GCDashList) gc->dashes = { (qreal) (unsigned char) v->dashes, (qreal) (unsigned char) v->dashes };
}

GC XCreateGC (Display * a0_, Drawable a1_, unsigned long mask, XGCValues *values)
{ MQ_FWD (XCreateGC, a0_, a0_, a1_, mask, values);
  GC gc = new _XGC;
  memset (&gc->v, 0, sizeof (XGCValues));
  gc->v.function = GXcopy;
  gc->v.plane_mask = ~0UL;
  gc->v.foreground = 0;
  gc->v.background = 1;
  gc->v.graphics_exposures = True;
  /* the protocol's defaults that are not zero: whole pie slices (FLTK's
   * round boxes are pies of 45 and 90 degrees), butt caps, dashes 4 4 */
  gc->v.arc_mode = ArcPieSlice;
  gc->v.cap_style = CapButt;
  gc->v.dashes = 4;
  gc_apply (gc, mask, values);
  return gc;
}

int XChangeGC (Display * a0_, GC gc, unsigned long mask, XGCValues *values) { MQ_FWD (XChangeGC, a0_, a0_, gc, mask, values); gc_apply (gc, mask, values); return 1; }
int XCopyGC (Display * a0_, GC src, unsigned long mask, GC dst) { MQ_FWD (XCopyGC, a0_, a0_, src, mask, dst); gc_apply (dst, mask, &src->v); return 1; }
Status XGetGCValues (Display * a0_, GC gc, unsigned long a2_, XGCValues *values) { MQ_FWD (XGetGCValues, a0_, a0_, gc, a2_, values); *values = gc->v; return 1; }
int XFreeGC (Display * a0_, GC gc) { MQ_FWD (XFreeGC, a0_, a0_, gc); if (gc != s_default_gc) delete gc; return 1; }
GContext XGContextFromGC (GC gc) { return (GContext) (quintptr) gc; }
int XSetForeground (Display * a0_, GC gc, unsigned long p) { MQ_FWD (XSetForeground, a0_, a0_, gc, p); gc->v.foreground = p; return 1; }
int XSetBackground (Display * a0_, GC gc, unsigned long p) { MQ_FWD (XSetBackground, a0_, a0_, gc, p); gc->v.background = p; return 1; }
int XSetFunction (Display * a0_, GC gc, int f) { MQ_FWD (XSetFunction, a0_, a0_, gc, f); gc->v.function = f; return 1; }
int XSetPlaneMask (Display * a0_, GC gc, unsigned long m) { MQ_FWD (XSetPlaneMask, a0_, a0_, gc, m); gc->v.plane_mask = m; return 1; }
int XSetState (Display * a0_, GC gc, unsigned long fg, unsigned long bg, int f, unsigned long m)
{ MQ_FWD (XSetState, a0_, a0_, gc, fg, bg, f, m);
  gc->v.foreground = fg;
  gc->v.background = bg;
  gc->v.function = f;
  gc->v.plane_mask = m;
  return 1;
}
int XSetFillStyle (Display * a0_, GC gc, int s) { MQ_FWD (XSetFillStyle, a0_, a0_, gc, s); gc->v.fill_style = s; return 1; }
int XSetFillRule (Display * a0_, GC gc, int r) { MQ_FWD (XSetFillRule, a0_, a0_, gc, r); gc->v.fill_rule = r; return 1; }
int XSetArcMode (Display * a0_, GC gc, int m) { MQ_FWD (XSetArcMode, a0_, a0_, gc, m); gc->v.arc_mode = m; return 1; }
int XSetFont (Display * a0_, GC gc, Font f) { MQ_FWD (XSetFont, a0_, a0_, gc, f); gc->v.font = f; return 1; }
int XSetTile (Display * a0_, GC gc, Pixmap t) { MQ_FWD (XSetTile, a0_, a0_, gc, t); gc->v.tile = t; return 1; }
int XSetStipple (Display * a0_, GC gc, Pixmap s) { MQ_FWD (XSetStipple, a0_, a0_, gc, s); gc->v.stipple = s; return 1; }
int XSetTSOrigin (Display * a0_, GC gc, int x, int y) { MQ_FWD (XSetTSOrigin, a0_, a0_, gc, x, y); gc->v.ts_x_origin = x; gc->v.ts_y_origin = y; return 1; }
int XSetGraphicsExposures (Display * a0_, GC gc, Bool b) { MQ_FWD (XSetGraphicsExposures, a0_, a0_, gc, b); gc->v.graphics_exposures = b; return 1; }
int XSetSubwindowMode (Display * a0_, GC gc, int m) { MQ_FWD (XSetSubwindowMode, a0_, a0_, gc, m); gc->v.subwindow_mode = m; return 1; }
int XSetClipOrigin (Display * a0_, GC gc, int x, int y) { MQ_FWD (XSetClipOrigin, a0_, a0_, gc, x, y); gc->v.clip_x_origin = x; gc->v.clip_y_origin = y; return 1; }
int XSetClipMask (Display * a0_, GC gc, Pixmap m) { MQ_FWD (XSetClipMask, a0_, a0_, gc, m); gc->v.clip_mask = m; gc->has_clip_rects = false; return 1; }

int XSetLineAttributes (Display * a0_, GC gc, unsigned int width, int style, int cap, int join)
{ MQ_FWD (XSetLineAttributes, a0_, a0_, gc, width, style, cap, join);
  gc->v.line_width = width; gc->v.line_style = style; gc->v.cap_style = cap; gc->v.join_style = join;
  return 1;
}

int XSetDashes (Display * a0_, GC gc, int offset, _Xconst char *list, int n)
{ MQ_FWD (XSetDashes, a0_, a0_, gc, offset, list, n);
  gc->v.dash_offset = offset;
  gc->dashes.clear ();
  for (int i = 0; i < n; i++) gc->dashes << (unsigned char) list[i];
  if (gc->dashes.size () % 2) gc->dashes += gc->dashes;
  return 1;
}

int XSetClipRectangles (Display * a0_, GC gc, int x, int y, XRectangle *rects, int n, int a6_)
{ MQ_FWD (XSetClipRectangles, a0_, a0_, gc, x, y, rects, n, a6_);
  gc->clip_rects.clear ();
  for (int i = 0; i < n; i++) gc->clip_rects << QRect (rects[i].x, rects[i].y, rects[i].width, rects[i].height);
  gc->v.clip_x_origin = x;
  gc->v.clip_y_origin = y;
  gc->has_clip_rects = true;
  return 1;
}

GC XtGetGC (Widget, XtGCMask mask, XGCValues *values) { return XCreateGC (mq_display, 0, mask, values); }
GC XtAllocateGC (Widget, Cardinal, XtGCMask mask, XGCValues *values, XtGCMask, XtGCMask) { return XCreateGC (mq_display, 0, mask, values); }
void XtReleaseGC (Widget, GC gc) { XFreeGC (mq_display, gc); }
void XtDestroyGC (GC gc) { XFreeGC (mq_display, gc); }

/* ---------- drawing ---------- */
int XDrawPoint (Display * a0_, Drawable d, GC gc, int x, int y)
{ MQ_FWD (XDrawPoint, a0_, a0_, d, gc, x, y);
  GcPainter g (d, gc, false);
  if (g.ok) g.p.drawPoint (x, y);
  return 1;
}

int XDrawPoints (Display * a0_, Drawable d, GC gc, XPoint *pts, int n, int mode)
{ MQ_FWD (XDrawPoints, a0_, a0_, d, gc, pts, n, mode);
  GcPainter g (d, gc, false);
  if (!g.ok) return 0;
  int x = 0, y = 0;
  for (int i = 0; i < n; i++) {
    if (mode == CoordModePrevious && i) { x += pts[i].x; y += pts[i].y; } else { x = pts[i].x; y = pts[i].y; }
    g.p.drawPoint (x, y);
  }
  return 1;
}

int XDrawLine (Display * a0_, Drawable d, GC gc, int x1, int y1, int x2, int y2)
{ MQ_FWD (XDrawLine, a0_, a0_, d, gc, x1, y1, x2, y2);
  GcPainter g (d, gc, false);
  if (g.ok) g.p.drawLine (x1, y1, x2, y2);
  return 1;
}

static QPolygon make_poly (XPoint *pts, int n, int mode)
{
  QPolygon poly;
  int x = 0, y = 0;
  for (int i = 0; i < n; i++) {
    if (mode == CoordModePrevious && i) { x += pts[i].x; y += pts[i].y; } else { x = pts[i].x; y = pts[i].y; }
    poly << QPoint (x, y);
  }
  return poly;
}

int XDrawLines (Display * a0_, Drawable d, GC gc, XPoint *pts, int n, int mode)
{ MQ_FWD (XDrawLines, a0_, a0_, d, gc, pts, n, mode);
  GcPainter g (d, gc, false);
  if (g.ok) g.p.drawPolyline (make_poly (pts, n, mode));
  return 1;
}

int XDrawSegments (Display * a0_, Drawable d, GC gc, XSegment *segs, int n)
{ MQ_FWD (XDrawSegments, a0_, a0_, d, gc, segs, n);
  GcPainter g (d, gc, false);
  if (!g.ok) return 0;
  for (int i = 0; i < n; i++) g.p.drawLine (segs[i].x1, segs[i].y1, segs[i].x2, segs[i].y2);
  return 1;
}

int XDrawRectangle (Display * a0_, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h)
{ MQ_FWD (XDrawRectangle, a0_, a0_, d, gc, x, y, w, h);
  GcPainter g (d, gc, false);
  if (g.ok) g.p.drawRect (x, y, w, h);
  return 1;
}

int XDrawRectangles (Display * a0_, Drawable d, GC gc, XRectangle *r, int n)
{ MQ_FWD (XDrawRectangles, a0_, a0_, d, gc, r, n);
  GcPainter g (d, gc, false);
  if (!g.ok) return 0;
  for (int i = 0; i < n; i++) g.p.drawRect (r[i].x, r[i].y, r[i].width, r[i].height);
  return 1;
}

int XFillRectangle (Display * a0_, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h)
{ MQ_FWD (XFillRectangle, a0_, a0_, d, gc, x, y, w, h);
  GcPainter g (d, gc, true);
  if (g.ok) g.p.drawRect (x, y, w, h);
  return 1;
}

int XFillRectangles (Display * a0_, Drawable d, GC gc, XRectangle *r, int n)
{ MQ_FWD (XFillRectangles, a0_, a0_, d, gc, r, n);
  GcPainter g (d, gc, true);
  if (!g.ok) return 0;
  for (int i = 0; i < n; i++) g.p.drawRect (r[i].x, r[i].y, r[i].width, r[i].height);
  return 1;
}

int XDrawArc (Display * a0_, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2)
{ MQ_FWD (XDrawArc, a0_, a0_, d, gc, x, y, w, h, a1, a2);
  GcPainter g (d, gc, false);
  if (g.ok) g.p.drawArc (x, y, w, h, a1 / 4, a2 / 4);
  return 1;
}

int XDrawArcs (Display *dpy, Drawable d, GC gc, XArc *arcs, int n)
{ MQ_FWD (XDrawArcs, dpy, dpy, d, gc, arcs, n);
  for (int i = 0; i < n; i++) XDrawArc (dpy, d, gc, arcs[i].x, arcs[i].y, arcs[i].width, arcs[i].height, arcs[i].angle1, arcs[i].angle2);
  return 1;
}

int XFillArc (Display * a0_, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2)
{ MQ_FWD (XFillArc, a0_, a0_, d, gc, x, y, w, h, a1, a2);
  GcPainter g (d, gc, true);
  if (!g.ok) return 0;
  if (qAbs (a2) >= 360 * 64) g.p.drawEllipse (x, y, w, h);
  else if (gc->v.arc_mode == ArcChord) g.p.drawChord (x, y, w, h, a1 / 4, a2 / 4);
  else g.p.drawPie (x, y, w, h, a1 / 4, a2 / 4);
  return 1;
}

int XFillArcs (Display *dpy, Drawable d, GC gc, XArc *arcs, int n)
{ MQ_FWD (XFillArcs, dpy, dpy, d, gc, arcs, n);
  for (int i = 0; i < n; i++) XFillArc (dpy, d, gc, arcs[i].x, arcs[i].y, arcs[i].width, arcs[i].height, arcs[i].angle1, arcs[i].angle2);
  return 1;
}

int XFillPolygon (Display * a0_, Drawable d, GC gc, XPoint *pts, int n, int a5_, int mode)
{ MQ_FWD (XFillPolygon, a0_, a0_, d, gc, pts, n, a5_, mode);
  GcPainter g (d, gc, true);
  if (g.ok) g.p.drawPolygon (make_poly (pts, n, mode), gc->v.fill_rule == WindingRule ? Qt::WindingFill : Qt::OddEvenFill);
  return 1;
}

/* X's core fonts are bitmaps: drawing a string again over itself changes
 * nothing, and programs rely on that (XForms redraws labels without
 * clearing them). Antialiased glyphs would darken with every pass, so a
 * string drawn exactly where the same string was drawn, with the pixels
 * still as it left them, is not drawn again. */
struct TextMark { int x, y; QString text; Font font; unsigned long fg; QRect rect; QImage after; };
static QHash<Drawable, QList<TextMark>> &text_marks ()
{
  static QHash<Drawable, QList<TextMark>> &h = *new QHash<Drawable, QList<TextMark>>;   /* outlives the program's static objects */
  return h;
}

static void draw_text (Drawable d, GC gc, int x, int y, const QString &text, bool image)
{
  if (MqBdfFont *bf = gc ? bdf_for (gc->v.font) : nullptr) {
    GcPainter g (d, gc, false, true);
    if (!g.ok) return;
    QVector<uint> codes = char_codes (text);
    int depth = drawables ().value (d).depth;
    if (image)   /* the font's whole height, under the string's advance */
      g.p.fillRect (x, y - bf->ascent, mq_bdf_text_width (bf, codes.constData (), codes.size ()), bf->ascent + bf->descent,
                    gc_color (gc->v.background, depth));
    QColor fg = g.p.pen ().color ();
    QPoint o;
    QImage ink = mq_bdf_render (bf, codes.constData (), codes.size (), fg.rgb (), &o);
    if (!ink.isNull ()) g.p.drawImage (x + o.x (), y + o.y (), ink);
    return;
  }
  QFont f = mq_font_for (gc->v.font);
  QImage *img = target (d);
  bool plain = !image && img && gc && gc->v.function == GXcopy && !gc->has_clip_rects
               && (!gc->v.clip_mask || gc->v.clip_mask == None) && gc->v.fill_style == FillSolid;
  QRect dev;
  if (plain) {
    QFontMetrics fm (f);
    QRect r = fm.boundingRect (text).translated (x, y).adjusted (-2, -2, 2, 2);
    qreal dpr = img->devicePixelRatio ();
    dev = QRectF (r.x () * dpr, r.y () * dpr, r.width () * dpr, r.height () * dpr).toAlignedRect () & img->rect ();
    for (const TextMark &m : text_marks ().value (d))
      if (m.x == x && m.y == y && m.font == gc->v.font && m.fg == gc->v.foreground && m.text == text && m.rect == dev
          && img->copy (dev) == m.after) return;
  }
  {
  GcPainter g (d, gc, false, true);
  if (!g.ok) return;
  g.p.setFont (f);
  if (image) {
    QFontMetrics fm (f);
    g.p.fillRect (x, y - fm.ascent (), x_text_width (f, text), fm.ascent () + fm.descent (),
                  gc_color (gc->v.background, drawables ().value (d).depth));
  }
  /* each glyph at its integer X position */
  QRawFont raw = QRawFont::fromFont (f);
  QList<quint32> glyphs = raw.isValid () ? raw.glyphIndexesForString (text) : QList<quint32> ();
  bool all = glyphs.size () == text.size () && !glyphs.contains (0u);
  if (!all) g.p.drawText (x, y, text);   /* glyphs from fallback fonts: Qt places them */
  else {
    QList<QPointF> pos;
    pos.reserve (text.size ());
    int px = x;
    for (QChar c : text) { pos << QPointF (px, y); px += x_advance (f, c); }
    QGlyphRun run;
    run.setRawFont (raw);
    run.setGlyphIndexes (glyphs);
    run.setPositions (pos);
    g.p.drawGlyphRun (QPointF (0, 0), run);
  }
  }
  if (plain && !dev.isEmpty ()) {
    if (text_marks ().size () > 4096) text_marks ().clear ();
    QList<TextMark> &marks = text_marks ()[d];
    for (int i = 0; i < marks.size (); i++)
      if (marks[i].x == x && marks[i].y == y && marks[i].text == text) { marks.removeAt (i); break; }
    if (marks.size () >= 64) marks.removeFirst ();
    marks.append ({ x, y, text, gc->v.font, gc->v.foreground, dev, img->copy (dev) });
  }
}

int XDrawString (Display * a0_, Drawable d, GC gc, int x, int y, _Xconst char *s, int len)
{ MQ_FWD (XDrawString, a0_, a0_, d, gc, x, y, s, len);
  draw_text (d, gc, x, y, QString::fromLatin1 (s, len), false);
  return 1;
}

int XDrawImageString (Display * a0_, Drawable d, GC gc, int x, int y, _Xconst char *s, int len)
{ MQ_FWD (XDrawImageString, a0_, a0_, d, gc, x, y, s, len);
  draw_text (d, gc, x, y, QString::fromLatin1 (s, len), true);
  return 1;
}

int XDrawString16 (Display * a0_, Drawable d, GC gc, int x, int y, _Xconst XChar2b *s, int len)
{ MQ_FWD (XDrawString16, a0_, a0_, d, gc, x, y, s, len);
  QString t;
  for (int i = 0; i < len; i++) t += QChar ((s[i].byte1 << 8) | s[i].byte2);
  draw_text (d, gc, x, y, t, false);
  return 1;
}

int XDrawImageString16 (Display * a0_, Drawable d, GC gc, int x, int y, _Xconst XChar2b *s, int len)
{ MQ_FWD (XDrawImageString16, a0_, a0_, d, gc, x, y, s, len);
  QString t;
  for (int i = 0; i < len; i++) t += QChar ((s[i].byte1 << 8) | s[i].byte2);
  draw_text (d, gc, x, y, t, true);
  return 1;
}

int XDrawText16 (Display *dpy, Drawable d, GC gc, int x, int y, XTextItem16 *items, int n)
{ MQ_FWD (XDrawText16, dpy, dpy, d, gc, x, y, items, n);
  for (int i = 0; i < n; i++) {
    x += items[i].delta;
    if (items[i].font != None) XSetFont (dpy, gc, items[i].font);
    XDrawString16 (dpy, d, gc, x, y, items[i].chars, items[i].nchars);
    x += XTextWidth16 (XQueryFont (dpy, gc->v.font), items[i].chars, items[i].nchars);
  }
  return 1;
}

int XDrawText (Display *dpy, Drawable d, GC gc, int x, int y, XTextItem *items, int n)
{ MQ_FWD (XDrawText, dpy, dpy, d, gc, x, y, items, n);
  for (int i = 0; i < n; i++) {
    x += items[i].delta;
    if (items[i].font != None) XSetFont (dpy, gc, items[i].font);
    XDrawString (dpy, d, gc, x, y, items[i].chars, items[i].nchars);
    x += XTextWidth (XQueryFont (dpy, gc->v.font), items[i].chars, items[i].nchars);
  }
  return 1;
}

/* X's 16 raster operations on 24-bit pixels: QPainter has only some of
 * them (FOX draws greyed icons with GXandInverted, then GXor) */
static quint32 raster_op (int f, quint32 s, quint32 d)
{
  switch (f) {
  case GXclear: return 0;
  case GXand: return s & d;
  case GXandReverse: return s & ~d;
  case GXcopy: return s;
  case GXandInverted: return ~s & d;
  case GXnoop: return d;
  case GXxor: return s ^ d;
  case GXor: return s | d;
  case GXnor: return ~(s | d);
  case GXequiv: return ~s ^ d;
  case GXinvert: return ~d;
  case GXorReverse: return s | ~d;
  case GXcopyInverted: return ~s;
  case GXorInverted: return ~s | d;
  case GXnand: return ~(s & d);
  default: return ~0u;   /* GXset */
  }
}

/* src (logical size) combined with what is at (dx, dy) by the GC's
 * function and plane mask, then put there as a plain copy, clipped as
 * the GC clips */
static void draw_raster_op (Drawable dst, GC gc, int dx, int dy, const QImage &src)
{
  QImage *d = target (dst);
  if (!d) return;
  QImage under = logical_copy (*d, dx, dy, src.width (), src.height ()).convertToFormat (QImage::Format_RGB32);
  QImage s = src.convertToFormat (QImage::Format_RGB32);
  quint32 planes = gc->v.plane_mask & 0xffffff;
  for (int y = 0; y < s.height (); y++) {
    const quint32 *sp = (const quint32 *) s.constScanLine (y);
    quint32 *up = (quint32 *) under.scanLine (y);
    for (int x = 0; x < s.width (); x++) {
      quint32 dv = up[x] & 0xffffff, v = raster_op (gc->v.function, sp[x] & 0xffffff, dv);
      up[x] = 0xff000000 | (((v & planes) | (dv & ~planes)) & 0xffffff);
    }
  }
  _XGC copy = *gc;
  copy.v.function = GXcopy;
  GcPainter g (dst, &copy, true);
  if (g.ok) g.p.drawImage (dx, dy, under);
}

int XCopyArea (Display * a0_, Drawable src, Drawable dst, GC gc, int sx, int sy, unsigned int w, unsigned int h, int dx, int dy)
{ MQ_FWD (XCopyArea, a0_, a0_, src, dst, gc, sx, sy, w, h, dx, dy);
  QImage *s = target (src);
  if (!s) return 0;
  if (gc->v.function != GXcopy || (gc->v.plane_mask & 0xffffff) != 0xffffff) {
    draw_raster_op (dst, gc, dx, dy, logical_copy (*s, sx, sy, w, h));
    return 1;
  }
  QImage piece = device_copy (*s, sx, sy, w, h);   /* QPainter converts between pixel ratios */
  GcPainter g (dst, gc, true);
  if (g.ok) g.p.drawImage (dx, dy, piece);
  return 1;
}

int XCopyPlane (Display * a0_, Drawable src, Drawable dst, GC gc, int sx, int sy, unsigned int w, unsigned int h, int dx, int dy, unsigned long a10_)
{ MQ_FWD (XCopyPlane, a0_, a0_, src, dst, gc, sx, sy, w, h, dx, dy, a10_);
  QImage *s = target (src);
  if (!s) return 0;
  QImage piece = logical_copy (*s, sx, sy, w, h);
  QImage out (piece.size (), QImage::Format_ARGB32);
  QColor fg = mq_color (gc->v.foreground), bg = mq_color (gc->v.background);
  for (int y = 0; y < piece.height (); y++)
    for (int x = 0; x < piece.width (); x++)
      out.setPixelColor (x, y, (piece.pixel (x, y) & 0xffffff) ? fg : bg);
  if (gc->v.function != GXcopy || (gc->v.plane_mask & 0xffffff) != 0xffffff) {
    draw_raster_op (dst, gc, dx, dy, out);
    return 1;
  }
  GcPainter g (dst, gc, true);
  if (g.ok) g.p.drawImage (dx, dy, out);
  return 1;
}

/* ---------- pixmaps and bitmaps ---------- */
Pixmap XCreatePixmap (Display * a0_, Drawable a1_, unsigned int w, unsigned int h, unsigned int depth)
{ MQ_FWD (XCreatePixmap, a0_, a0_, a1_, w, h, depth);
  QImage img (QSize (qMax (1u, w), qMax (1u, h)), QImage::Format_RGB32);
  img.fill (Qt::black);
  return new_pixmap (img, depth == 1 ? 1 : 24);
}

int XFreePixmap (Display * a0_, Pixmap p) { MQ_FWD (XFreePixmap, a0_, a0_, p); drawables ().remove (p); return 1; }

static QImage bitmap_image (const char *data, unsigned int w, unsigned int h, QColor fg, QColor bg)
{
  QImage img (w, h, QImage::Format_RGB32);
  int bpl = (w + 7) / 8;
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) {
      bool bit = ((unsigned char) data[y * bpl + x / 8]) & (1 << (x % 8));   /* XBM: LSB first */
      img.setPixelColor (x, y, bit ? fg : bg);
    }
  return img;
}

Pixmap XCreateBitmapFromData (Display * a0_, Drawable a1_, _Xconst char *data, unsigned int w, unsigned int h)
{ MQ_FWD (XCreateBitmapFromData, a0_, a0_, a1_, data, w, h);
  return new_pixmap (bitmap_image (data, w, h, Qt::white, Qt::black), 1);
}

Pixmap XCreatePixmapFromBitmapData (Display * a0_, Drawable a1_, char *data, unsigned int w, unsigned int h, unsigned long fg, unsigned long bg, unsigned int depth)
{ MQ_FWD (XCreatePixmapFromBitmapData, a0_, a0_, a1_, data, w, h, fg, bg, depth);
  return new_pixmap (bitmap_image (data, w, h, depth == 1 ? QColor (fg ? Qt::white : Qt::black) : mq_color (fg),
                                   depth == 1 ? QColor (bg ? Qt::white : Qt::black) : mq_color (bg)), depth == 1 ? 1 : 24);
}

int XReadBitmapFile (Display * a0_, Drawable a1_, _Xconst char *filename, unsigned int *w, unsigned int *h, Pixmap *bitmap, int *xh, int *yh)
{ MQ_FWD (XReadBitmapFile, a0_, a0_, a1_, filename, w, h, bitmap, xh, yh);
  QImage img (QString::fromLocal8Bit (filename));
  if (img.isNull ()) return BitmapOpenFailed;
  QImage mono (img.size (), QImage::Format_RGB32);
  for (int y = 0; y < img.height (); y++)
    for (int x = 0; x < img.width (); x++)
      mono.setPixelColor (x, y, qGray (img.pixel (x, y)) < 128 ? Qt::white : Qt::black);
  *bitmap = new_pixmap (mono, 1);
  if (w) *w = img.width ();
  if (h) *h = img.height ();
  if (xh) *xh = -1;
  if (yh) *yh = -1;
  return BitmapSuccess;
}

/* ---------- XImage ----------
 * Images keep the layout their creator gives them (programs build XYBitmap
 * images by hand and call XInitImage): XYBitmap / XYPixmap and ZPixmap with
 * 1, 4, 8, 16, 24 or 32 bits per pixel, either bit and byte order. Our own
 * images (XGetImage, XCreateImage of depth 24) are 32-bit ZPixmap. */
static unsigned long unit_read (const unsigned char *p, int bytes, int order)
{
  unsigned long v = 0;
  for (int i = 0; i < bytes; i++) v |= (unsigned long) p[order == LSBFirst ? i : bytes - 1 - i] << (8 * i);
  return v;
}
static void unit_write (unsigned char *p, int bytes, int order, unsigned long v)
{
  for (int i = 0; i < bytes; i++) p[order == LSBFirst ? i : bytes - 1 - i] = (v >> (8 * i)) & 0xff;
}

/* the address of the bitmap unit holding bit x of row y, and the bit in it */
static unsigned char *bit_unit (XImage *im, int x, int y, int *bit, int *bytes)
{
  int unit = im->bitmap_unit == 16 || im->bitmap_unit == 32 ? im->bitmap_unit : 8;
  int bx = x + im->xoffset;
  *bytes = unit / 8;
  int in = bx % unit;
  *bit = im->bitmap_bit_order == LSBFirst ? in : unit - 1 - in;
  return (unsigned char *) im->data + y * im->bytes_per_line + (bx / unit) * (*bytes);
}

static unsigned long img_get_pixel (XImage *im, int x, int y)
{
  if (im->format != ZPixmap || im->bits_per_pixel == 1) {
    int bit, bytes;
    unsigned char *u = bit_unit (im, x, y, &bit, &bytes);
    return (unit_read (u, bytes, im->byte_order) >> bit) & 1;
  }
  unsigned char *row = (unsigned char *) im->data + y * im->bytes_per_line;
  switch (im->bits_per_pixel) {
  case 4: { unsigned char b = row[x / 2]; return (x & 1) ? (b >> 4) : (b & 0xf); }
  case 8: return row[x];
  case 16: return unit_read (row + 2 * x, 2, im->byte_order);
  case 24: return unit_read (row + 3 * x, 3, im->byte_order);
  default: return unit_read (row + 4 * x, 4, im->byte_order) & (im->depth >= 32 ? 0xffffffffUL : 0xffffffUL);
  }
}

static int img_put_pixel (XImage *im, int x, int y, unsigned long p)
{
  if (im->format != ZPixmap || im->bits_per_pixel == 1) {
    int bit, bytes;
    unsigned char *u = bit_unit (im, x, y, &bit, &bytes);
    unsigned long v = unit_read (u, bytes, im->byte_order);
    v = (p & 1) ? v | (1UL << bit) : v & ~(1UL << bit);
    unit_write (u, bytes, im->byte_order, v);
    return 1;
  }
  unsigned char *row = (unsigned char *) im->data + y * im->bytes_per_line;
  switch (im->bits_per_pixel) {
  case 4: { unsigned char &b = row[x / 2]; b = (x & 1) ? ((b & 0x0f) | ((p & 0xf) << 4)) : ((b & 0xf0) | (p & 0xf)); break; }
  case 8: row[x] = p; break;
  case 16: unit_write (row + 2 * x, 2, im->byte_order, p); break;
  case 24: unit_write (row + 3 * x, 3, im->byte_order, p); break;
  default: unit_write (row + 4 * x, 4, im->byte_order, p); break;
  }
  return 1;
}

static int img_destroy (XImage *im) { free (im->data); free (im->obdata); free (im); return 1; }

static int bytes_per_line_for (XImage *im)
{
  int pad = im->bitmap_pad > 0 ? im->bitmap_pad : 32;
  long bits = im->format == ZPixmap ? (long) im->width * im->bits_per_pixel : (long) im->width + im->xoffset;
  return (int) (((bits + pad - 1) / pad) * (pad / 8));
}

static XImage *img_sub_image (XImage *im, int x, int y, unsigned int w, unsigned int h);
static int img_add_pixel (XImage *im, long value)
{
  if (im->format != ZPixmap || im->bits_per_pixel == 1) return 0;
  for (int y = 0; y < im->height; y++)
    for (int x = 0; x < im->width; x++) img_put_pixel (im, x, y, img_get_pixel (im, x, y) + value);
  return 0;
}

static void init_image_funcs (XImage *im)
{
  im->f.get_pixel = img_get_pixel;
  im->f.put_pixel = img_put_pixel;
  im->f.destroy_image = img_destroy;
  im->f.sub_image = img_sub_image;
  im->f.add_pixel = img_add_pixel;
}

static XImage *img_sub_image (XImage *im, int x, int y, unsigned int w, unsigned int h)
{
  auto *sub = (XImage *) calloc (1, sizeof (XImage));
  *sub = *im;
  sub->width = w; sub->height = h; sub->xoffset = 0; sub->obdata = nullptr;
  sub->bytes_per_line = bytes_per_line_for (sub);
  sub->data = (char *) calloc (1, (size_t) sub->bytes_per_line * h + 1);
  init_image_funcs (sub);
  for (unsigned r = 0; r < h && y + (int) r < im->height; r++)
    for (unsigned c = 0; c < w && x + (int) c < im->width; c++)
      img_put_pixel (sub, c, r, img_get_pixel (im, x + c, y + r));
  return sub;
}

static XImage *make_ximage (int w, int h, char *data)
{
  auto *im = (XImage *) calloc (1, sizeof (XImage));
  im->width = w; im->height = h; im->format = ZPixmap; im->data = data;
  im->byte_order = LSBFirst; im->bitmap_unit = 32; im->bitmap_bit_order = LSBFirst; im->bitmap_pad = 32;
  im->depth = 24; im->bytes_per_line = w * 4; im->bits_per_pixel = 32;
  im->red_mask = 0xff0000; im->green_mask = 0xff00; im->blue_mask = 0xff;
  init_image_funcs (im);
  return im;
}

XImage *XCreateImage (Display * a0_, Visual * a1_, unsigned int depth, int format, int offset, char *data, unsigned int w, unsigned int h, int pad, int bpl)
{ MQ_FWD (XCreateImage, a0_, a0_, a1_, depth, format, offset, data, w, h, pad, bpl);
  auto *im = (XImage *) calloc (1, sizeof (XImage));
  im->width = w; im->height = h; im->format = format; im->xoffset = offset; im->data = data;
  im->depth = depth;
  im->byte_order = LSBFirst; im->bitmap_unit = 32; im->bitmap_bit_order = LSBFirst;
  im->bitmap_pad = pad ? pad : 32;
  im->bits_per_pixel = format != ZPixmap || depth == 1 ? 1 : depth <= 4 ? 4 : depth <= 8 ? 8 : depth <= 16 ? 16 : 32;
  if (depth > 8) { im->red_mask = 0xff0000; im->green_mask = 0xff00; im->blue_mask = 0xff; }
  im->bytes_per_line = bpl ? bpl : bytes_per_line_for (im);
  init_image_funcs (im);
  return im;
}

/* the image's fields are the caller's: only the functions are filled in */
Status XInitImage (XImage *im)
{
  if (!im || im->width < 0 || im->height < 0 || im->xoffset < 0 || im->depth < 1 || im->depth > 32) return 0;
  if (im->format != ZPixmap && im->format != XYBitmap && im->format != XYPixmap) return 0;
  if (im->bitmap_pad != 8 && im->bitmap_pad != 16 && im->bitmap_pad != 32) return 0;
  if (im->bytes_per_line == 0) im->bytes_per_line = bytes_per_line_for (im);
  init_image_funcs (im);
  return 1;
}

XImage *XGetImage (Display * a0_, Drawable d, int x, int y, unsigned int w, unsigned int h, unsigned long a6_, int a7_)
{ MQ_FWD (XGetImage, a0_, a0_, d, x, y, w, h, a6_, a7_);
  QImage *s = target (d);
  if (!s) return nullptr;
  QImage part = logical_copy (*s, x, y, w, h).convertToFormat (QImage::Format_RGB32);
  char *data = (char *) malloc (w * h * 4);
  for (unsigned r = 0; r < h; r++) memcpy (data + r * w * 4, part.constScanLine (r), w * 4);
  return make_ximage (w, h, data);
}

/* an area read into the program's own image at (dx, dy) */
XImage *XGetSubImage (Display *dpy, Drawable d, int x, int y, unsigned int w, unsigned int h, unsigned long planes,
                      int format, XImage *dest, int dx, int dy)
{ MQ_FWD (XGetSubImage, dpy, dpy, d, x, y, w, h, planes, format, dest, dx, dy);
  QImage *s = target (d);
  if (!s || !dest) return nullptr;
  if (!dest->f.put_pixel) {
    if (!dest->bytes_per_line) dest->bytes_per_line = bytes_per_line_for (dest);
    init_image_funcs (dest);
  }
  QImage part = logical_copy (*s, x, y, w, h).convertToFormat (QImage::Format_RGB32);
  for (unsigned r = 0; r < h && dy + (int) r < dest->height; r++)
    for (unsigned c = 0; c < w && dx + (int) c < dest->width; c++)
      XPutPixel (dest, dx + c, dy + r, part.pixel (c, r) & 0xffffff);
  return dest;
}

int XPutImage (Display * a0_, Drawable d, GC gc, XImage *im, int sx, int sy, int dx, int dy, unsigned int w, unsigned int h)
{ MQ_FWD (XPutImage, a0_, a0_, d, gc, im, sx, sy, dx, dy, w, h);
  if (!im || !im->data) return 0;
  /* a struct the program filled in itself, without XInitImage (FLTK's):
   * Xlib sends its bytes as they are; we read them through the functions */
  if (!im->f.get_pixel) {
    if (!im->bytes_per_line) im->bytes_per_line = bytes_per_line_for (im);
    init_image_funcs (im);
  }
  QImage img (w, h, QImage::Format_RGB32);
  /* an XYBitmap is drawn in the GC's foreground (1) and background (0);
   * other formats are pixel values, a depth-1 one too (FOX's icon masks:
   * its GC has foreground and background both all ones) */
  bool bitmap = im->format == XYBitmap, mono = !bitmap && im->depth == 1;
  QRgb fg = gc ? mq_color (gc->v.foreground).rgb () : 0xff000000, bg = gc ? mq_color (gc->v.background).rgb () : 0xffffffff;
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) {
      unsigned long p = XGetPixel (im, sx + x, sy + y);
      img.setPixel (x, y, bitmap ? (p ? fg : bg) : mono ? (p ? 0xffffffff : 0xff000000) : 0xff000000 | p);
    }
  GcPainter g (d, gc, true);
  if (g.ok) g.p.drawImage (dx, dy, img);
  return 1;
}

/* ---------- fonts ---------- */
Font XLoadFont (Display * a0_, _Xconst char *name)
{ MQ_FWD (XLoadFont, a0_, a0_, name);
  if (MqBdfFont *bf = name ? mq_bdf_open (QString::fromLatin1 (name)) : nullptr) {
    Font id = alloc_id ();
    bdf_fonts ().insert (id, bf);
    QFont f = QFontDatabase::systemFont (QFontDatabase::GeneralFont);
    f.setPixelSize (qMax (1, bf->ascent + bf->descent - 2));
    fonts ().insert (id, f);
    return id;
  }
  bool ok;
  QFont f = mq_font_from_xlfd (QString::fromLatin1 (name), &ok);
  Font id = alloc_id ();
  fonts ().insert (id, f);
  return id;
}

XFontStruct *XQueryFont (Display * a0_, XID fid) { MQ_FWD (XQueryFont, a0_, a0_, fid); return make_font_struct (fid, mq_font_for (fid)); }

XFontStruct *XLoadQueryFont (Display *d, _Xconst char *name)
{ MQ_FWD (XLoadQueryFont, d, d, name);
  Font id = XLoadFont (d, name);
  return make_font_struct (id, mq_font_for (id));
}

int XFreeFont (Display * a0_, XFontStruct *fs) { MQ_FWD (XFreeFont, a0_, a0_, fs); if (fs) { fonts ().remove (fs->fid); bdf_fonts ().remove (fs->fid); free (fs->per_char); free (fs); } return 1; }
int XUnloadFont (Display * a0_, Font f) { MQ_FWD (XUnloadFont, a0_, a0_, f); fonts ().remove (f); bdf_fonts ().remove (f); return 1; }

int XTextWidth (XFontStruct *fs, _Xconst char *s, int len)
{
  if (MqBdfFont *bf = fs ? bdf_for (fs->fid) : nullptr) {
    QVector<uint> c = char_codes (QString::fromLatin1 (s, len));
    return mq_bdf_text_width (bf, c.constData (), c.size ());
  }
  return x_text_width (mq_font_for (fs ? fs->fid : 0), QString::fromLatin1 (s, len));
}

int XTextWidth16 (XFontStruct *fs, _Xconst XChar2b *s, int len)
{
  QString t;
  for (int i = 0; i < len; i++) t += QChar ((s[i].byte1 << 8) | s[i].byte2);
  if (MqBdfFont *bf = fs ? bdf_for (fs->fid) : nullptr) {
    QVector<uint> c = char_codes (t);
    return mq_bdf_text_width (bf, c.constData (), c.size ());
  }
  return x_text_width (mq_font_for (fs ? fs->fid : 0), t);
}

static int text_extents (XFontStruct *fs, const QString &t, int *dir, int *ascent, int *descent, XCharStruct *overall)
{
  if (MqBdfFont *bf = fs ? bdf_for (fs->fid) : nullptr) {
    QVector<uint> c = char_codes (t);
    XCharStruct o;
    mq_bdf_extents (bf, c.constData (), c.size (), &o);
    if (dir) *dir = FontLeftToRight;
    if (ascent) *ascent = bf->ascent;
    if (descent) *descent = bf->descent;
    if (overall) *overall = o;
    return 1;
  }
  QFontMetrics fm (mq_font_for (fs ? fs->fid : 0));
  QRect br = fm.boundingRect (t);
  if (dir) *dir = FontLeftToRight;
  if (ascent) *ascent = fm.ascent ();
  if (descent) *descent = fm.descent ();
  if (overall) {
    overall->width = x_text_width (mq_font_for (fs ? fs->fid : 0), t);
    overall->ascent = -br.top ();
    overall->descent = br.bottom ();
    overall->lbearing = br.left ();
    overall->rbearing = br.right ();
  }
  return 1;
}

int XTextExtents (XFontStruct *fs, _Xconst char *s, int len, int *dir, int *ascent, int *descent, XCharStruct *overall)
{
  return text_extents (fs, QString::fromLatin1 (s, len), dir, ascent, descent, overall);
}

/* the server's answer for a font by id: the same metrics */
int XQueryTextExtents (Display *dpy, XID font, _Xconst char *s, int len, int *dir, int *ascent, int *descent, XCharStruct *overall)
{ MQ_FWD (XQueryTextExtents, dpy, dpy, font, s, len, dir, ascent, descent, overall);
  XFontStruct fs = {};
  fs.fid = font;
  return text_extents (&fs, QString::fromLatin1 (s, len), dir, ascent, descent, overall);
}
int XQueryTextExtents16 (Display *dpy, XID font, _Xconst XChar2b *s, int len, int *dir, int *ascent, int *descent, XCharStruct *overall)
{ MQ_FWD (XQueryTextExtents16, dpy, dpy, font, s, len, dir, ascent, descent, overall);
  XFontStruct fs = {};
  fs.fid = font;
  QString t;
  for (int i = 0; i < len; i++) t += QChar ((s[i].byte1 << 8) | s[i].byte2);
  return text_extents (&fs, t, dir, ascent, descent, overall);
}

/* two-byte characters (byte1 the high byte), as XTextWidth16 */
int XTextExtents16 (XFontStruct *fs, _Xconst XChar2b *s, int len, int *dir, int *ascent, int *descent, XCharStruct *overall)
{
  QString t;
  for (int i = 0; i < len; i++) t += QChar ((s[i].byte1 << 8) | s[i].byte2);
  return text_extents (fs, t, dir, ascent, descent, overall);
}

} /* extern "C" */

/* X's font name patterns: '*' any run of characters, '?' one, case ignored */
static bool xlfd_glob (const char *p, const char *s)
{
  for (; *p; p++, s++) {
    if (*p == '*') {
      while (p[1] == '*') p++;
      if (!p[1]) return true;
      for (; *s; s++) if (xlfd_glob (p + 1, s)) return true;
      return false;
    }
    if (!*s) return false;
    if (*p != '?' && tolower ((unsigned char) *p) != tolower ((unsigned char) *s)) return false;
  }
  return !*s;
}

/* The classic core fonts of an X server (the 75/100 dpi bitmap sizes and
 * the scalable name, size 0), as full XLFD names, the ones the pattern
 * matches. Loading any of them gives the Qt font mq_font_from_xlfd maps it
 * to. */
static QList<QByteArray> core_font_names (const char *pattern)
{
  struct Face { const char *foundry, *family, *addstyle, *slants, *spacing, *encodings; };
  static const Face faces[] = {
    { "adobe", "helvetica", "", "ro", "p", "iso10646-1 iso8859-1" },
    { "adobe", "courier", "", "ro", "m", "iso10646-1 iso8859-1" },
    { "adobe", "times", "", "ri", "p", "iso10646-1 iso8859-1" },
    { "adobe", "new century schoolbook", "", "ri", "p", "iso10646-1 iso8859-1" },
    { "adobe", "utopia", "", "ri", "p", "iso10646-1 iso8859-1" },
    { "adobe", "symbol", "", "r", "p", "adobe-fontspecific" },
    { "b&h", "lucida", "sans", "ri", "p", "iso10646-1 iso8859-1" },
    { "b&h", "lucidabright", "", "ri", "p", "iso10646-1 iso8859-1" },
    { "b&h", "lucidatypewriter", "sans", "r", "m", "iso10646-1 iso8859-1" },
    { "misc", "fixed", "", "r", "c", "iso10646-1 iso8859-1" },
    { "itc", "zapf dingbats", "", "r", "p", "adobe-fontspecific" } };
  static const int sizes[] = { 8, 10, 11, 12, 14, 17, 18, 20, 24, 25, 34, 0 };
  QList<QByteArray> out;
  for (const Face &f : faces)
    for (const char *weight : { "medium", "bold" })
      for (const char *sl = f.slants; *sl; sl++)
        for (const QByteArray &enc : QByteArray (f.encodings).split (' '))
          for (int px : sizes) {
            int pt = px ? (px * 720 + 50) / 100 / 10 * 10 : 0;   /* at 100 dpi */
            int avg = px ? px * (f.spacing[0] == 'p' ? 5 : 6) : 0;
            int res = px ? 100 : 0;
            char name[256];
            snprintf (name, sizeof name, "-%s-%s-%s-%c-normal-%s-%d-%d-%d-%d-%s-%d-%s", f.foundry, f.family, weight, *sl,
                      f.addstyle, px, pt, res, res, f.spacing, avg, enc.constData ());
            if (xlfd_glob (pattern, name)) out << name;
          }
  return out;
}

extern "C" {
char **XListFonts (Display * a0_, _Xconst char *pattern, int a2_, int *count)
{ MQ_FWD (XListFonts, a0_, a0_, pattern, a2_, count);
  QStringList bdf = pattern ? mq_bdf_list (QString::fromLatin1 (pattern)) : QStringList ();
  if (!bdf.isEmpty ()) {   /* bitmap fonts by their own names */
    int n = qMin ((int) bdf.size (), qMax (1, a2_));
    char **list = (char **) malloc ((n + 1) * sizeof (char *));
    for (int i = 0; i < n; i++) list[i] = strdup (bdf[i].toLatin1 ().constData ());
    list[n] = nullptr;
    *count = n;
    return list;
  }
  /* an XLFD pattern with wildcards: the core fonts a server lists (FLTK
   * picks the size it wants among them, or fills in a scalable name's) */
  if (pattern && *pattern == '-' && strpbrk (pattern, "*?")) {
    QList<QByteArray> names = core_font_names (pattern);
    if (!names.isEmpty ()) {
      int n = qMin ((int) names.size (), qMax (1, a2_));
      char **list = (char **) malloc ((n + 1) * sizeof (char *));
      for (int i = 0; i < n; i++) list[i] = strdup (names[i].constData ());
      list[n] = nullptr;
      *count = n;
      return list;
    }
  }
  char **list = (char **) malloc (2 * sizeof (char *));
  list[0] = strdup (pattern ? pattern : "fixed");
  list[1] = nullptr;
  *count = 1;
  return list;
}

int XFreeFontNames (char **list) { if (list) { for (char **p = list; *p; p++) free (*p); free (list); } return 1; }

/* ---------- keysyms ---------- */
} /* extern "C" */

/* the character a keysym types, as Xlib's XLookupString finds it: Latin-1
 * keysyms, Unicode keysyms (0x01000000 + code point), the legacy keysyms of
 * keysymdef.h (Cyrillic, Greek, the euro sign ...), the keypad, and the
 * control characters of Return, Tab ...; with Control, ASCII @..~ become
 * control characters. 0: the key types nothing */
uint mq_keysym_ucs (KeySym k)
{
  if ((k >= 0x20 && k <= 0x7e) || (k >= 0xa0 && k <= 0xff)) return (uint) k;
  if ((k & 0xff000000) == 0x01000000) return (uint) (k & 0xffffff);
  static const struct { unsigned ks, ucs; } table[] = {
#include "generated/keysym_ucs.inc"
  };
  unsigned lo = 0, hi = sizeof table / sizeof table[0];
  while (lo < hi) {
    unsigned mid = (lo + hi) / 2;
    if (table[mid].ks == k) return table[mid].ucs;
    if (table[mid].ks < k) lo = mid + 1; else hi = mid;
  }
  if (k >= XK_KP_0 && k <= XK_KP_9) return '0' + (uint) (k - XK_KP_0);
  switch (k) {
  case XK_KP_Space: return ' ';
  case XK_KP_Multiply: return '*';
  case XK_KP_Add: return '+';
  case XK_KP_Separator: return ',';
  case XK_KP_Subtract: return '-';
  case XK_KP_Decimal: return '.';
  case XK_KP_Divide: return '/';
  case XK_KP_Equal: return '=';
  case XK_Return: case XK_KP_Enter: return '\r';
  case XK_BackSpace: return '\b';
  case XK_Tab: case XK_KP_Tab: return '\t';
  case XK_Linefeed: return '\n';
  case XK_Escape: return 0x1b;
  case XK_Delete: return 0x7f;
  default: return 0;
  }
}

uint mq_keysym_text (KeySym k, unsigned state)
{
  uint c = mq_keysym_ucs (k);
  if (c && (state & ControlMask)) {
    if (c >= '@' && c <= '~') c &= 0x1f;
    else if (c == ' ') c = 0;
  }
  return c;
}

/* Keycodes. X's are 8 bits (KeyCode), and programs keep them in tables
 * that size (FLTK's key vector), so this "server" gives each keysym a code
 * of its own: Latin-1 characters their own value, BackSpace ... Escape
 * their low byte (8 ... 0x1b), the other keys programs know by name codes
 * from what Latin-1 leaves free (0x0c ... 0x1f, 0x7f ... 0x9f), and any
 * other keysym (non-Latin text, keypad, F13 ...) one of the last free
 * codes, reused round-robin. An event's exact keysym is also kept by its
 * time and code (mq_event_keysym): text lookups never depend on a code
 * that was reused since. */
namespace {
struct Keycodes {
  KeySym sym[256] = {};
  QHash<KeySym, unsigned> code;
  QVector<unsigned> pool;   /* the round-robin codes */
  int next = 0;
  void set (unsigned c, KeySym k) { sym[c] = k; code.insert (k, c); }
  Keycodes ()
  {
    for (unsigned c = 0x20; c < 0x7f; c++) set (c, c);
    for (unsigned c = 0xa0; c < 0x100; c++) set (c, c);
    for (KeySym k : { XK_BackSpace, XK_Tab, XK_Linefeed, XK_Clear, XK_Return, XK_Pause, XK_Scroll_Lock, XK_Sys_Req, XK_Escape })
      set (k & 0xff, k);
    QVector<unsigned> free;
    for (unsigned c = 8; c < 0x20; c++) if (!sym[c]) free.append (c);
    for (unsigned c = 0x7f; c < 0xa0; c++) free.append (c);
    static const KeySym named[] = {
      XK_Home, XK_Left, XK_Up, XK_Right, XK_Down, XK_Prior, XK_Next, XK_End, XK_Begin, XK_Insert, XK_Delete,
      XK_Menu, XK_Print, XK_Help, XK_Num_Lock, XK_Caps_Lock, XK_Shift_L, XK_Shift_R, XK_Control_L, XK_Control_R,
      XK_Alt_L, XK_Alt_R, XK_Meta_L, XK_Meta_R, XK_Super_L, XK_Super_R, XK_ISO_Left_Tab, XK_KP_Enter,
      XK_F1, XK_F2, XK_F3, XK_F4, XK_F5, XK_F6, XK_F7, XK_F8, XK_F9, XK_F10, XK_F11, XK_F12 };
    int i = 0;
    for (KeySym k : named) set (free[i++], k);
    pool = free.mid (i);
  }
  unsigned of (KeySym k)
  {
    if (k == NoSymbol) return 0;
    auto it = code.constFind (k);
    if (it != code.constEnd ()) return it.value ();
    unsigned c = pool[next];
    next = (next + 1) % pool.size ();
    code.remove (sym[c]);
    set (c, k);
    return c;
  }
};
Keycodes &keycodes () { static Keycodes &k = *new Keycodes; return k; }
/* recent key events' keysyms */
struct RecentKey { Time time; unsigned code; KeySym sym; };
RecentKey s_recent[64];
int s_recent_next = 0;
}

unsigned mq_keysym_keycode (KeySym k) { return keycodes ().of (k); }
KeySym mq_keycode_keysym (unsigned code) { return code < 256 ? keycodes ().sym[code] : (KeySym) code; }

unsigned mq_key_event_code (KeySym k, Time time)
{
  unsigned c = mq_keysym_keycode (k);
  s_recent[s_recent_next] = { time, c, k };
  s_recent_next = (s_recent_next + 1) % 64;
  return c;
}

KeySym mq_event_keysym (const XKeyEvent *e)
{
  for (int i = 1; i <= 64; i++) {
    const RecentKey &r = s_recent[(s_recent_next - i + 64) % 64];
    if (r.code == e->keycode && r.time == e->time && r.sym) return r.sym;
  }
  return mq_keycode_keysym (e->keycode);
}

extern "C" {
KeySym XStringToKeysym (_Xconst char *s)
{
  if (!s || !*s) return NoSymbol;
  auto it = keysym_names ().constFind (s);
  if (it != keysym_names ().constEnd ()) return it.value ();
  if (!s[1]) return (unsigned char) s[0];
  if (s[0] == 'U' && strlen (s) >= 5) return 0x01000000 | strtoul (s + 1, nullptr, 16);
  return NoSymbol;
}

char *XKeysymToString (KeySym k)
{
  for (auto it = keysym_names ().constBegin (); it != keysym_names ().constEnd (); ++it)
    if (it.value () == k) return const_cast<char *> (it.key ().constData ());
  /* Unicode keysyms are named U+hex, as Xlib names them ("U20AC") */
  if ((k & 0xff000000) == 0x01000000) {
    static QHash<KeySym, QByteArray> &names = *new QHash<KeySym, QByteArray>;   /* outlives the program's static objects */
    QByteArray &n = names[k];
    if (n.isEmpty ()) n = "U" + QByteArray::number ((qulonglong) (k & 0xffffff), 16).toUpper ().rightJustified (4, '0');
    return n.data ();
  }
  return nullptr;
}

KeySym XLookupKeysym (XKeyEvent *e, int index)
{
  KeySym k = mq_event_keysym (e);
  if (index == 0 && k < 0x100) return tolower ((int) k);
  return k;
}

KeySym XKeycodeToKeysym (Display * a0_, KeyCode kc, int index)
{ MQ_FWD (XKeycodeToKeysym, a0_, a0_, kc, index);
  KeySym k = mq_keycode_keysym (kc);
  if (index == 0 && k < 0x100) return tolower ((int) k);
  return k;
}

KeyCode XKeysymToKeycode (Display * a0_, KeySym k) { MQ_FWD (XKeysymToKeycode, a0_, a0_, k); return (KeyCode) mq_keysym_keycode (k); }

/* ---- the bit of XKB programs use ---------------------------------------
 * Detectable auto-repeat: a held key sends presses only, no release
 * between repeats (xfe asks for it). Qt marks the repeats' releases, so
 * they are dropped once a program has asked (see mq_qt_to_xevent_win). */
extern "C++" { bool mq_detectable_autorepeat = false; }

Bool XkbSetDetectableAutoRepeat (Display *dpy, Bool detectable, Bool *supported)
{ MQ_FWD (XkbSetDetectableAutoRepeat, dpy, dpy, detectable, supported);
  mq_detectable_autorepeat = detectable;
  if (supported) *supported = True;
  return detectable;
}

Bool XkbGetDetectableAutoRepeat (Display *dpy, Bool *supported)
{ MQ_FWD (XkbGetDetectableAutoRepeat, dpy, dpy, supported);
  if (supported) *supported = True;
  return mq_detectable_autorepeat;
}

Bool XkbLibraryVersion (int *major, int *minor)
{
  bool ok = !major || !minor || *major == XkbMajorVersion;
  if (major) *major = XkbMajorVersion;
  if (minor) *minor = XkbMinorVersion;
  return ok;
}

Bool XkbQueryExtension (Display *dpy, int *opcode, int *event, int *error, int *major, int *minor)
{ MQ_FWD (XkbQueryExtension, dpy, dpy, opcode, event, error, major, minor);
  if (opcode) *opcode = 0;
  if (event) *event = 0;
  if (error) *error = 0;
  if (major) *major = XkbMajorVersion;
  if (minor) *minor = XkbMinorVersion;
  return True;
}

KeySym XkbKeycodeToKeysym (Display *dpy, KeyCode kc, int group, int level)
{ MQ_FWD (XkbKeycodeToKeysym, dpy, dpy, kc, group, level);
  return group == 0 ? XKeycodeToKeysym (dpy, kc, level) : NoSymbol;
}

int XLookupString (XKeyEvent *e, char *buf, int n, KeySym *keysym, XComposeStatus *)
{
  KeySym k = mq_event_keysym (e);
  if (keysym) *keysym = k;
  uint c = mq_keysym_text (k, e->state);
  if (!c || n < 1) return 0;
  /* Latin-1 as the Xlib specification says; other characters in the
   * locale's encoding */
  QByteArray b = c < 0x100 ? QByteArray (1, (char) c) : mq_mb_encode (QString::fromUcs4 ((const char32_t *) &c, 1));
  int len = qMin ((int) b.size (), n);
  memcpy (buf, b.constData (), len);
  if (len < n) buf[len] = 0;
  return len;
}

void XConvertCase (KeySym k, KeySym *lower, KeySym *upper)
{
  *lower = *upper = k;
  if (k < 0x100) {
    *lower = tolower ((int) k);
    *upper = toupper ((int) k);
    if (k >= 0xc0 && k <= 0xde && k != 0xd7) *lower = k + 0x20;      /* Latin-1 letters */
    if (k >= 0xe0 && k <= 0xfe && k != 0xf7) *upper = k - 0x20;
  } else if ((k & 0xff000000) == 0x01000000) {
    char32_t c = (char32_t) (k & 0xffffff);
    *lower = 0x01000000 | QChar::toLower (c);
    *upper = 0x01000000 | QChar::toUpper (c);
  }
}

int XDisplayKeycodes (Display * a0_, int *min, int *max) { MQ_FWD (XDisplayKeycodes, a0_, a0_, min, max); *min = 8; *max = 255; return 1; }
int XRefreshKeyboardMapping (XMappingEvent *) { return 1; }
/* The modifier map, as a PC keyboard's usually is: Shift, Lock, Control,
 * Mod1 Alt and Meta (Qt's Alt arrives as Mod1Mask), Mod2 Num Lock, Mod4
 * Super (Qt's Meta, Mod4Mask). Keycodes are XKeysymToKeycode's. Programs
 * may change it (XView adds rows of its own); it is kept for them. */
static int modmap_per = 0;
static QVector<KeyCode> modmap;
static void modmap_init ()
{
  if (modmap_per) return;
  modmap_per = 3;
  modmap = QVector<KeyCode> (8 * modmap_per, 0);
  auto set = [] (int row, std::initializer_list<KeySym> ks) {
    int i = 0;
    for (KeySym k : ks) modmap[row * modmap_per + i++] = XKeysymToKeycode (nullptr, k);
  };
  set (ShiftMapIndex, { XK_Shift_L, XK_Shift_R });
  set (LockMapIndex, { XK_Caps_Lock });
  set (ControlMapIndex, { XK_Control_L, XK_Control_R });
  set (Mod1MapIndex, { XK_Alt_L, XK_Alt_R, XK_Meta_L });
  set (Mod2MapIndex, { XK_Num_Lock });
  set (Mod4MapIndex, { XK_Super_L, XK_Super_R });
}

XModifierKeymap *XNewModifiermap (int per)
{
  XModifierKeymap *m = (XModifierKeymap *) malloc (sizeof (XModifierKeymap));
  m->max_keypermod = per;
  m->modifiermap = per > 0 ? (KeyCode *) calloc (8 * per, sizeof (KeyCode)) : nullptr;
  return m;
}

XModifierKeymap *XGetModifierMapping (Display * a0_)
{ MQ_FWD (XGetModifierMapping, a0_, a0_);
  modmap_init ();
  XModifierKeymap *m = XNewModifiermap (modmap_per);
  memcpy (m->modifiermap, modmap.constData (), 8 * modmap_per);
  return m;
}

int XSetModifierMapping (Display * a0_, XModifierKeymap *m)
{ MQ_FWD (XSetModifierMapping, a0_, a0_, m);
  modmap_init ();
  if (m->max_keypermod <= 0) return MappingFailed;
  modmap_per = m->max_keypermod;
  modmap = QVector<KeyCode> (m->modifiermap, m->modifiermap + 8 * modmap_per);
  return MappingSuccess;
}

int XFreeModifiermap (XModifierKeymap *m) { if (m) free (m->modifiermap); free (m); return 1; }

/* Xlib's own (ModMap.c): put a keycode in a row, widening the map */
XModifierKeymap *XInsertModifiermapEntry (XModifierKeymap *map, KeyCode kc, int row)
{
  int per = map->max_keypermod;
  for (int i = 0; i < per; i++)
    if (map->modifiermap[row * per + i] == kc) return map;
  for (int i = 0; i < per; i++)
    if (!map->modifiermap[row * per + i]) { map->modifiermap[row * per + i] = kc; return map; }
  XModifierKeymap *wider = XNewModifiermap (per + 1);
  for (int r = 0; r < 8; r++)
    for (int i = 0; i < per; i++) wider->modifiermap[r * (per + 1) + i] = map->modifiermap[r * per + i];
  XFreeModifiermap (map);
  wider->modifiermap[row * (per + 1) + per] = kc;
  return wider;
}

XModifierKeymap *XDeleteModifiermapEntry (XModifierKeymap *map, KeyCode kc, int row)
{
  for (int i = 0; i < map->max_keypermod; i++)
    if (map->modifiermap[row * map->max_keypermod + i] == kc) map->modifiermap[row * map->max_keypermod + i] = 0;
  return map;
}

/* Qt delivers up to five buttons (the wheel as buttons 4 and 5) */
int XGetPointerMapping (Display * a0_, unsigned char *map, int n)
{ MQ_FWD (XGetPointerMapping, a0_, a0_, map, n);
  for (int i = 0; i < 5 && i < n; i++) map[i] = (unsigned char) (i + 1);
  return 5;
}

/* ---------- geometry strings ---------- */
int XParseGeometry (_Xconst char *s, int *x, int *y, unsigned int *w, unsigned int *h)
{
  int mask = NoValue;
  if (!s) return mask;
  const char *p = s;
  if (*p == '=') p++;
  char *end;
  if (*p && *p != '+' && *p != '-' && *p != 'x') {
    *w = strtoul (p, &end, 10);
    if (end != p) { mask |= WidthValue; p = end; }
  }
  if (*p == 'x' || *p == 'X') {
    p++;
    *h = strtoul (p, &end, 10);
    if (end != p) { mask |= HeightValue; p = end; }
  }
  if (*p == '+' || *p == '-') {
    bool neg = *p == '-';
    p++;
    *x = strtol (p, &end, 10);
    if (neg) { *x = -*x; mask |= XNegative; }
    mask |= XValue;
    p = end;
    if (*p == '+' || *p == '-') {
      neg = *p == '-';
      p++;
      *y = strtol (p, &end, 10);
      if (neg) { *y = -*y; mask |= YNegative; }
      mask |= YValue;
    }
  }
  return mask;
}

int XWMGeometry (Display * a0_, int a1_, _Xconst char *user, _Xconst char *def, unsigned int a4_, XSizeHints * a5_, int *x, int *y, int *w, int *h, int *gravity)
{ MQ_FWD (XWMGeometry, a0_, a0_, a1_, user, def, a4_, a5_, x, y, w, h, gravity);
  unsigned int uw = 0, uh = 0;
  int ux = 0, uy = 0;
  int mask = XParseGeometry (def, &ux, &uy, &uw, &uh);
  mask |= XParseGeometry (user, &ux, &uy, &uw, &uh);
  if (mask & WidthValue) *w = uw;
  if (mask & HeightValue) *h = uh;
  if (mask & XValue) *x = ux;
  if (mask & YValue) *y = uy;
  if (gravity) *gravity = NorthWestGravity;
  return mask;
}

/* ---------- shape extension: window masks ---------- */
Bool XShapeQueryExtension (Display * a0_, int *event_base, int *error_base)
{ MQ_FWD (XShapeQueryExtension, a0_, a0_, event_base, error_base);
  if (event_base) *event_base = 64;
  if (error_base) *error_base = 128;
  return True;
}

Status XShapeQueryVersion (Display * a0_, int *major, int *minor) { MQ_FWD (XShapeQueryVersion, a0_, a0_, major, minor); *major = 1; *minor = 1; return 1; }

void XShapeCombineMask (Display * a0_, Window dest, int a2_, int x, int y, Pixmap src, int op)
{ MQ_FWD (XShapeCombineMask, a0_, a0_, dest, a2_, x, y, src, op);
  QWidget *qw = window_widget (dest);
  if (!qw) return;
  qw = qw->window ();
  if (src == None) { qw->clearMask (); return; }
  QImage img = drawables ().value (src).image;
  if (img.isNull ()) return;
  QRegion r (mq_set_bits (img));
  r.translate (x, y);
  qw->setMask (op == ShapeSet || qw->mask ().isEmpty () ? r : qw->mask () + r);
}

void XShapeCombineRectangles (Display * a0_, Window dest, int a2_, int x, int y, XRectangle *rects, int n, int a7_, int a8_)
{ MQ_FWD (XShapeCombineRectangles, a0_, a0_, dest, a2_, x, y, rects, n, a7_, a8_);
  QWidget *qw = window_widget (dest);
  if (!qw) return;
  QRegion r;
  for (int i = 0; i < n; i++) r += QRect (rects[i].x + x, rects[i].y + y, rects[i].width, rects[i].height);
  qw->window ()->setMask (r);
}

} /* extern "C" */

/* ======================================================================
 * Regions (QRegion) and the context manager
 * ====================================================================== */
/* Xlib's own layout first (X11/Xregion.h): programs read size, numRects,
 * rects and extents directly (FLTK draws a masked image rectangle by
 * rectangle); the QRegion after them is what we compute with, and every
 * change copies it back into the public fields (mq_region_sync) */
struct XRegionBox { short x1, x2, y1, y2; };
struct _XRegion {
  long size = 0;
  long numRects = 0;
  XRegionBox *rects = nullptr;
  XRegionBox extents = { 0, 0, 0, 0 };
  QRegion r;
  ~_XRegion () { free (rects); }
};
static Region mq_region_sync (Region g)
{
  long n = g->r.rectCount ();
  if (n > g->size) {
    g->rects = (XRegionBox *) realloc (g->rects, n * sizeof (XRegionBox));
    g->size = n;
  }
  g->numRects = 0;
  for (const QRect &q : g->r) g->rects[g->numRects++] = { (short) q.x (), (short) (q.x () + q.width ()), (short) q.y (), (short) (q.y () + q.height ()) };
  QRect b = g->r.boundingRect ();
  g->extents = n ? XRegionBox { (short) b.x (), (short) (b.x () + b.width ()), (short) b.y (), (short) (b.y () + b.height ()) } : XRegionBox { 0, 0, 0, 0 };
  return g;
}
QRegion mq_region_qt (Region r) { return r ? r->r : QRegion (); }
Region mq_region_for (const QRect &r) { auto *g = new _XRegion; g->r = QRegion (r); return mq_region_sync (g); }
void mq_region_free (Region r) { delete r; }

extern "C" {

Region XCreateRegion (void) { return new _XRegion; }
int XDestroyRegion (Region r) { delete r; return 1; }
Bool XEmptyRegion (Region r) { return !r || r->r.isEmpty (); }
Bool XEqualRegion (Region a, Region b) { return a->r == b->r; }
Bool XPointInRegion (Region r, int x, int y) { return r->r.contains (QPoint (x, y)); }
int XRectInRegion (Region r, int x, int y, unsigned int w, unsigned int h)
{
  QRect rect (x, y, w, h);
  if (!r->r.intersects (rect)) return RectangleOut;
  return (r->r & QRegion (rect)) == QRegion (rect) ? RectangleIn : RectanglePart;
}
int XClipBox (Region r, XRectangle *out)
{
  QRect b = r->r.boundingRect ();
  out->x = b.x (); out->y = b.y (); out->width = b.width (); out->height = b.height ();
  return 1;
}
int XOffsetRegion (Region r, int dx, int dy) { r->r.translate (dx, dy); mq_region_sync (r); return 1; }
int XShrinkRegion (Region r, int dx, int dy)
{
  QRegion out;
  for (const QRect &q : r->r) out += q.adjusted (dx, dy, -dx, -dy);
  r->r = out;
  mq_region_sync (r);
  return 1;
}
int XUnionRectWithRegion (XRectangle *rect, Region src, Region dst) { dst->r = src->r + QRect (rect->x, rect->y, rect->width, rect->height); mq_region_sync (dst); return 1; }
int XUnionRegion (Region a, Region b, Region dst) { dst->r = a->r + b->r; mq_region_sync (dst); return 1; }
int XIntersectRegion (Region a, Region b, Region dst) { dst->r = a->r & b->r; mq_region_sync (dst); return 1; }
int XSubtractRegion (Region a, Region b, Region dst) { dst->r = a->r - b->r; mq_region_sync (dst); return 1; }
int XXorRegion (Region a, Region b, Region dst) { dst->r = a->r ^ b->r; mq_region_sync (dst); return 1; }
Region XPolygonRegion (XPoint *pts, int n, int rule)
{
  QPolygon p;
  for (int i = 0; i < n; i++) p << QPoint (pts[i].x, pts[i].y);
  auto *r = new _XRegion;
  r->r = QRegion (p, rule == WindingRule ? Qt::WindingFill : Qt::OddEvenFill);
  return mq_region_sync (r);
}

int XSetRegion (Display *, GC gc, Region r)
{
  gc->clip_rects.clear ();
  for (const QRect &q : r->r) gc->clip_rects << q;
  gc->v.clip_x_origin = gc->v.clip_y_origin = 0;
  gc->has_clip_rects = true;
  return 1;
}

/* the X context manager: data per (resource id, context) */
static QHash<QPair<XID, XContext>, XPointer> &contexts ()
{
  static QHash<QPair<XID, XContext>, XPointer> &h = *new QHash<QPair<XID, XContext>, XPointer>;   /* outlives the program's static objects */
  return h;
}

int XSaveContext (Display *, XID rid, XContext ctx, _Xconst char *data) { contexts ().insert ({ rid, ctx }, (XPointer) data); return 0; }
int XFindContext (Display *, XID rid, XContext ctx, XPointer *data)
{
  auto it = contexts ().constFind ({ rid, ctx });
  if (it == contexts ().constEnd ()) return XCNOENT;
  *data = it.value ();
  return 0;
}
int XDeleteContext (Display *, XID rid, XContext ctx) { return contexts ().remove ({ rid, ctx }) ? 0 : XCNOENT; }

} /* extern "C" */

/* ---------- cut buffer 0, error texts, display name ---------- */
extern "C" {
char *XFetchBytes (Display *d, int *nbytes)
{ MQ_FWD (XFetchBytes, d, d, nbytes);
  QByteArray t = mq_mb_encode (QGuiApplication::clipboard ()->text (QClipboard::Selection));
  if (t.isEmpty ()) t = mq_mb_encode (QGuiApplication::clipboard ()->text ());
  if (nbytes) *nbytes = t.size ();
  if (t.isEmpty ()) return nullptr;
  char *out = (char *) malloc (t.size () + 1);
  memcpy (out, t.constData (), t.size () + 1);
  return out;
}

int XStoreBytes (Display *d, _Xconst char *bytes, int nbytes)
{ MQ_FWD (XStoreBytes, d, d, bytes, nbytes);
  QString t = mq_mb_decode (bytes, nbytes);
  if (QGuiApplication::clipboard ()->supportsSelection ()) QGuiApplication::clipboard ()->setText (t, QClipboard::Selection);
  return 1;
}

int XGetErrorText (Display *d, int code, char *buf, int len)
{ MQ_FWD (XGetErrorText, d, d, code, buf, len);
  static const char *names[] = { "Success", "BadRequest", "BadValue", "BadWindow", "BadPixmap", "BadAtom", "BadCursor",
                                 "BadFont", "BadMatch", "BadDrawable", "BadAccess", "BadAlloc", "BadColor", "BadGC",
                                 "BadIDChoice", "BadName", "BadLength", "BadImplementation" };
  if (buf && len > 0) {
    if (code >= 0 && code < (int) (sizeof names / sizeof *names)) snprintf (buf, len, "%s", names[code]);
    else snprintf (buf, len, "%d", code);
  }
  return 0;
}

int XGetErrorDatabaseText (Display *d, _Xconst char *name, _Xconst char *message, _Xconst char *def, char *buf, int len)
{ MQ_FWD (XGetErrorDatabaseText, d, d, name, message, def, buf, len);
  if (buf && len > 0) snprintf (buf, len, "%s", def ? def : "");
  return 0;
}

char *XDisplayString (Display *d)
{ MQ_FWD (XDisplayString, d, d);
  static QByteArray name;
  if (name.isEmpty ()) {
    name = qgetenv ("DISPLAY");
    if (name.isEmpty ()) name = ":qt";
  }
  return name.data ();
}
} /* extern "C" */

/* ---------- the rest of what Xmu and the Athena widgets call ---------- */
extern "C" {
int XSetWindowBorderPixmap (Display * a0_, Window a1_, Pixmap a2_) { MQ_FWD (XSetWindowBorderPixmap, a0_, a0_, a1_, a2_); return 1; }
int XRecolorCursor (Display * a0_, Cursor a1_, XColor *a2_, XColor *a3_) { MQ_FWD (XRecolorCursor, a0_, a0_, a1_, a2_, a3_); return 1; }
/* no other clients to kill or to outlive */
int XKillClient (Display * a0_, XID a1_) { MQ_FWD (XKillClient, a0_, a0_, a1_); return 1; }
int XSetCloseDownMode (Display * a0_, int a1_) { MQ_FWD (XSetCloseDownMode, a0_, a0_, a1_); return 1; }
/* standard colormaps: a TrueColor display has none to share */
Status XGetRGBColormaps (Display * a0_, Window a1_, XStandardColormap **maps, int *count, Atom a4_)
{ MQ_FWD (XGetRGBColormaps, a0_, a0_, a1_, maps, count, a4_); if (maps) *maps = nullptr; if (count) *count = 0; return 0; }
void XSetRGBColormaps (Display * a0_, Window a1_, XStandardColormap *a2_, int a3_, Atom a4_)
{ if (a0_ && a0_ != mq_display) { static auto real = (decltype (&XSetRGBColormaps)) mq_real_symbol ("XSetRGBColormaps"); if (real) real (a0_, a1_, a2_, a3_, a4_); } }
XStandardColormap *XAllocStandardColormap (void) { return (XStandardColormap *) calloc (1, sizeof (XStandardColormap)); }
/* extensions: their codes, no requests (CloseHook keeps its data there) */
XExtCodes *XAddExtension (Display *) { static int next = 128; auto *c = (XExtCodes *) calloc (1, sizeof (XExtCodes)); c->extension = next++; return c; }
typedef int (*CloseDisplayProc) (Display *, XExtCodes *);
CloseDisplayProc XESetCloseDisplay (Display *, int, CloseDisplayProc) { return nullptr; }
}

extern "C" {
/* the font's properties (XFontStruct.properties; ours carry few) */
Bool XGetFontProperty (XFontStruct *fs, Atom atom, unsigned long *value)
{
  if (!fs) return False;
  for (int i = 0; i < fs->n_properties; i++)
    if (fs->properties[i].name == atom) { if (value) *value = fs->properties[i].card32; return True; }
  return False;
}

/* an XBM file as XBM data: rows padded to bytes, least significant bit first */
int XReadBitmapFileData (_Xconst char *filename, unsigned int *w, unsigned int *h, unsigned char **data, int *xh, int *yh)
{
  QImage img (QString::fromLocal8Bit (filename));
  if (img.isNull ()) return BitmapOpenFailed;
  int bpl = (img.width () + 7) / 8;
  auto *bits = (unsigned char *) calloc (1, (size_t) bpl * img.height () + 1);
  for (int y = 0; y < img.height (); y++)
    for (int x = 0; x < img.width (); x++)
      if (qGray (img.pixel (x, y)) < 128) bits[y * bpl + x / 8] |= 1 << (x % 8);
  if (w) *w = img.width ();
  if (h) *h = img.height ();
  if (data) *data = bits; else free (bits);
  if (xh) *xh = -1;
  if (yh) *yh = -1;
  return BitmapSuccess;
}
}

/* ---------- locale text ---------- */
/* the C locale's codeset: glibc's name for ASCII, and musl's */
static bool c_codeset (const char *cs) { return !strcasecmp (cs, "ANSI_X3.4-1968") || !strcasecmp (cs, "ASCII"); }

static bool utf8_locale ()
{
  const char *cs = nl_langinfo (CODESET);
  return cs && (!strcasecmp (cs, "UTF-8") || !strcasecmp (cs, "utf8"));
}

/* valid UTF-8 sequences as UTF-8, every other byte as Latin-1: programs
 * join strings of both kinds (DDD: a Latin-1 copyright sign next to UTF-8
 * names) */
QString mq_decode_mixed (const QByteArray &b)
{
  QString out;
  out.reserve (b.size ());
  const unsigned char *p = (const unsigned char *) b.constData ();
  int n = b.size ();
  for (int i = 0; i < n;) {
    unsigned c = p[i];
    int len = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
    bool ok = len > 0 && i + len <= n;
    for (int k = 1; ok && k < len; k++) ok = (p[i + k] & 0xc0) == 0x80;
    if (ok && len > 1) {
      QString seq = QString::fromUtf8 ((const char *) p + i, len);
      /* overlong forms and surrogates decode to U+FFFD */
      if (seq.contains (QChar (0xfffd))) ok = false;
      else { out += seq; i += len; continue; }
    }
    out += QChar (c);   /* ASCII, or a stray byte read as Latin-1 */
    i++;
  }
  return out;
}

QString mq_mb_decode (const char *s, int len)
{
  if (!s) return QString ();
  QByteArray b = len < 0 ? QByteArray (s) : QByteArray (s, len);
  auto utf8 = QStringDecoder (QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
  QString u = utf8.decode (b);
  if (!utf8.hasError ()) return u;
  if (!utf8_locale ()) {
    /* another 8-bit codeset than Latin-1 (KOI8-R ...) */
    const char *cs = nl_langinfo (CODESET);
    if (cs && *cs && !c_codeset (cs) && strcasecmp (cs, "ISO-8859-1")) {
      auto local = QStringDecoder (cs, QStringDecoder::Flag::Stateless);
      if (local.isValid ()) {
        QString t = local.decode (b);
        if (!local.hasError ()) return t;
      }
    }
  }
  return mq_decode_mixed (b);
}

QByteArray mq_mb_encode (const QString &s)
{
  if (utf8_locale ()) return s.toUtf8 ();
  /* the C locale and Latin-1: what fits stays 8-bit, as it came in */
  bool latin1 = true;
  for (QChar c : s) if (c.unicode () > 0xff) { latin1 = false; break; }
  const char *cs = nl_langinfo (CODESET);
  if (!latin1 && cs && !c_codeset (cs)) {
    auto enc = QStringEncoder (cs, QStringEncoder::Flag::Stateless);
    if (enc.isValid ()) { QByteArray b = enc.encode (s); if (!enc.hasError ()) return b; }
  }
  return latin1 ? s.toLatin1 () : s.toUtf8 ();
}

/* ---------- font sets, input methods (Athena text widgets) ----------
 * A font set is one Qt font: Qt finds glyphs for every script itself.
 * Multibyte strings are in the locale's encoding, wide strings wchar_t.
 * Input methods are in xim.cpp. */
struct _XOC {
  XFontStruct *fs;
  char *base;
  char *name;
  XFontSetExtents ext;
};

extern "C" {
XFontSet XCreateFontSet (Display *d, _Xconst char *base, char ***missing, int *nmissing, char **def)
{ MQ_FWD (XCreateFontSet, d, d, base, missing, nmissing, def);
  if (missing) *missing = nullptr;
  if (nmissing) *nmissing = 0;
  if (def) *def = (char *) "";
  if (!base) return nullptr;
  /* the first pattern of the comma-separated list names the font */
  QByteArray first = QByteArray (base).split (',').first ().trimmed ();
  XFontStruct *fs = XLoadQueryFont (d, first.constData ());
  if (!fs) return nullptr;
  XFontSet set = (XFontSet) calloc (1, sizeof (struct _XOC));
  set->fs = fs;
  set->base = strdup (base);
  set->name = strdup (first.constData ());
  XRectangle r = { 0, (short) -fs->ascent, (unsigned short) fs->max_bounds.width, (unsigned short) (fs->ascent + fs->descent) };
  set->ext.max_ink_extent = r;
  set->ext.max_logical_extent = r;
  return set;
}

void XFreeFontSet (Display *d, XFontSet set)
{ MQ_FWD (XFreeFontSet, d, d, set);
  if (!set) return;
  XFreeFont (d, set->fs);
  free (set->base);
  free (set->name);
  free (set);
}

XFontSetExtents *XExtentsOfFontSet (XFontSet set) { return set ? &set->ext : nullptr; }

int XFontsOfFontSet (XFontSet set, XFontStruct ***fonts, char ***names)
{
  if (!set) return 0;
  *fonts = &set->fs;
  *names = &set->name;
  return 1;
}

char *XBaseFontNameListOfFontSet (XFontSet set) { return set ? set->base : nullptr; }
char *XLocaleOfFontSet (XFontSet) { const char *l = setlocale (LC_CTYPE, nullptr); return (char *) (l ? l : "C"); }
Bool XContextDependentDrawing (XFontSet) { return False; }
Bool XDirectionalDependentDrawing (XFontSet) { return False; }
Bool XContextualDrawing (XFontSet) { return False; }
}

QFont mq_fontset_qfont (XFontSet set) { return mq_font_for (set ? set->fs->fid : 0); }

static QString wc_string (const wchar_t *s, int len) { return QString::fromWCharArray (s, len); }

static int set_width (XFontSet set, const QString &t) { return x_text_width (mq_font_for (set ? set->fs->fid : 0), t); }

static int set_extents (XFontSet set, const QString &t, XRectangle *ink, XRectangle *logical)
{
  int w = set_width (set, t);
  XRectangle r = { 0, (short) (set ? -set->fs->ascent : 0), (unsigned short) w,
                   (unsigned short) (set ? set->fs->ascent + set->fs->descent : 0) };
  if (ink) *ink = r;
  if (logical) *logical = r;
  return w;
}

/* one rectangle per character (code point), placed along the line */
static Status set_per_char (XFontSet set, const QString &t, XRectangle *ink, XRectangle *logical, int size,
                            int *num_chars, XRectangle *overall_ink, XRectangle *overall_logical)
{
  QFont f = mq_font_for (set ? set->fs->fid : 0);
  short top = (short) (set ? -set->fs->ascent : 0);
  unsigned short height = (unsigned short) (set ? set->fs->ascent + set->fs->descent : 0);
  QList<uint> chars = t.toUcs4 ();
  if (num_chars) *num_chars = chars.size ();
  if (chars.size () > size) return 0;   /* as Xlib: the arrays are too small */
  int x = 0;
  for (int i = 0; i < chars.size (); i++) {
    int w = x_text_width (f, QString::fromUcs4 ((const char32_t *) &chars[i], 1));
    XRectangle r = { (short) x, top, (unsigned short) w, height };
    if (ink) ink[i] = r;
    if (logical) logical[i] = r;
    x += w;
  }
  XRectangle all = { 0, top, (unsigned short) x, height };
  if (overall_ink) *overall_ink = all;
  if (overall_logical) *overall_logical = all;
  return 1;
}

static void set_draw (Drawable d, XFontSet set, GC gc, int x, int y, const QString &t, bool image)
{
  if (!set || !gc) return;
  Font old = gc->v.font;
  gc->v.font = set->fs->fid;
  draw_text (d, gc, x, y, t, image);
  gc->v.font = old;
}

extern "C" {
int XmbTextEscapement (XFontSet set, _Xconst char *s, int len) { return set_width (set, mq_mb_decode (s, len)); }
int XwcTextEscapement (XFontSet set, _Xconst wchar_t *s, int len) { return set_width (set, wc_string (s, len)); }
int Xutf8TextEscapement (XFontSet set, _Xconst char *s, int len) { return set_width (set, QString::fromUtf8 (s, len)); }
int XmbTextExtents (XFontSet set, _Xconst char *s, int len, XRectangle *ink, XRectangle *logical) { return set_extents (set, mq_mb_decode (s, len), ink, logical); }
int XwcTextExtents (XFontSet set, _Xconst wchar_t *s, int len, XRectangle *ink, XRectangle *logical) { return set_extents (set, wc_string (s, len), ink, logical); }
int Xutf8TextExtents (XFontSet set, _Xconst char *s, int len, XRectangle *ink, XRectangle *logical) { return set_extents (set, QString::fromUtf8 (s, len), ink, logical); }
Status XmbTextPerCharExtents (XFontSet set, _Xconst char *s, int len, XRectangle *ink, XRectangle *logical, int size,
                              int *num_chars, XRectangle *overall_ink, XRectangle *overall_logical)
{
  return set_per_char (set, mq_mb_decode (s, len), ink, logical, size, num_chars, overall_ink, overall_logical);
}
Status XwcTextPerCharExtents (XFontSet set, _Xconst wchar_t *s, int len, XRectangle *ink, XRectangle *logical, int size,
                              int *num_chars, XRectangle *overall_ink, XRectangle *overall_logical)
{
  return set_per_char (set, wc_string (s, len), ink, logical, size, num_chars, overall_ink, overall_logical);
}
Status Xutf8TextPerCharExtents (XFontSet set, _Xconst char *s, int len, XRectangle *ink, XRectangle *logical, int size,
                                int *num_chars, XRectangle *overall_ink, XRectangle *overall_logical)
{
  return set_per_char (set, QString::fromUtf8 (s, len), ink, logical, size, num_chars, overall_ink, overall_logical);
}

void XmbDrawString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst char *s, int len) { set_draw (d, set, gc, x, y, mq_mb_decode (s, len), false); }
void XmbDrawImageString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst char *s, int len) { set_draw (d, set, gc, x, y, mq_mb_decode (s, len), true); }
void XwcDrawString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst wchar_t *s, int len) { set_draw (d, set, gc, x, y, wc_string (s, len), false); }
void XwcDrawImageString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst wchar_t *s, int len) { set_draw (d, set, gc, x, y, wc_string (s, len), true); }
void Xutf8DrawString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst char *s, int len) { set_draw (d, set, gc, x, y, QString::fromUtf8 (s, len), false); }
void Xutf8DrawImageString (Display *, Drawable d, XFontSet set, GC gc, int x, int y, _Xconst char *s, int len) { set_draw (d, set, gc, x, y, QString::fromUtf8 (s, len), true); }

void XmbDrawText (Display *, Drawable d, GC gc, int x, int y, XmbTextItem *items, int n)
{
  XFontSet set = nullptr;
  for (int i = 0; i < n; i++) {
    if (items[i].font_set) set = items[i].font_set;
    x += items[i].delta;
    QString t = mq_mb_decode (items[i].chars, items[i].nchars);
    set_draw (d, set, gc, x, y, t, false);
    x += set_width (set, t);
  }
}

/* wide-character text properties travel as UTF-8 */
int XwcTextListToTextProperty (Display *d, wchar_t **list, int count, XICCEncodingStyle style, XTextProperty *tp)
{
  QList<QByteArray> bytes;
  QList<char *> ptrs;
  for (int i = 0; i < count; i++) bytes << QString::fromWCharArray (list[i]).toUtf8 ();
  for (QByteArray &b : bytes) ptrs << b.data ();
  return Xutf8TextListToTextProperty (d, ptrs.data (), count, style, tp);
}

int XwcTextPropertyToTextList (Display *d, const XTextProperty *tp, wchar_t ***list, int *count)
{
  char **mb = nullptr;
  int n = 0;
  int ret = Xutf8TextPropertyToTextList (d, tp, &mb, &n);
  *list = (wchar_t **) calloc (n + 1, sizeof (wchar_t *));
  for (int i = 0; i < n; i++) {
    QString s = QString::fromUtf8 (mb[i]);
    (*list)[i] = (wchar_t *) calloc (s.size () + 1, sizeof (wchar_t));
    s.toWCharArray ((*list)[i]);
  }
  *count = n;
  XFreeStringList (mb);
  return ret;
}

void XwcFreeStringList (wchar_t **list)
{
  if (!list) return;
  for (wchar_t **p = list; *p; p++) free (*p);
  free (list);
}

/* the text of a key press, for the Xmb/Xutf8/Xwc lookups; a buffer that
 * is too small gets nothing and XBufferOverflow with the size needed */
static int lookup_bytes (XKeyEvent *e, const QByteArray &bytes, char *buf, int n, KeySym *keysym, Status *status)
{
  KeySym k = mq_event_keysym (e);
  if (keysym) *keysym = k;
  if (bytes.size () > n) {
    if (status) *status = XBufferOverflow;
    return bytes.size ();
  }
  memcpy (buf, bytes.constData (), bytes.size ());
  if (status) *status = bytes.isEmpty () ? (k ? XLookupKeySym : XLookupNone) : (k ? XLookupBoth : XLookupChars);
  return bytes.size ();
}

static QString key_text (XKeyEvent *e)
{
  char32_t c = mq_keysym_text (mq_event_keysym (e), e->state);
  return c ? QString::fromUcs4 (&c, 1) : QString ();
}

int XmbLookupString (XIC, XKeyPressedEvent *e, char *buf, int n, KeySym *keysym, Status *status) { return lookup_bytes (e, mq_mb_encode (key_text (e)), buf, n, keysym, status); }
int Xutf8LookupString (XIC, XKeyPressedEvent *e, char *buf, int n, KeySym *keysym, Status *status) { return lookup_bytes (e, key_text (e).toUtf8 (), buf, n, keysym, status); }
int XwcLookupString (XIC, XKeyPressedEvent *e, wchar_t *buf, int n, KeySym *keysym, Status *status)
{
  std::wstring w = key_text (e).toStdWString ();
  KeySym k = mq_event_keysym (e);
  if (keysym) *keysym = k;
  if ((int) w.size () > n) {
    if (status) *status = XBufferOverflow;
    return w.size ();
  }
  memcpy (buf, w.data (), w.size () * sizeof (wchar_t));
  if (status) *status = w.empty () ? (k ? XLookupKeySym : XLookupNone) : (k ? XLookupBoth : XLookupChars);
  return w.size ();
}

/* a nested list is the name/value pairs up to the NULL name */
XVaNestedList XVaCreateNestedList (int, ...)
{
  va_list ap;
  int n = 0;
  va_start (ap, 0);
  while (va_arg (ap, char *)) { (void) va_arg (ap, void *); n++; }
  va_end (ap);
  void **list = (void **) calloc (2 * n + 1, sizeof (void *));
  va_start (ap, 0);
  for (int i = 0; i < 2 * n; i++) list[i] = va_arg (ap, void *);
  va_end (ap);
  return list;
}

/* cut buffers: buffer 0 is the selection, the others are not kept */
char *XFetchBuffer (Display *d, int *nbytes, int buffer)
{
  if (buffer == 0) return XFetchBytes (d, nbytes);
  if (nbytes) *nbytes = 0;
  return nullptr;
}
int XStoreBuffer (Display *d, _Xconst char *bytes, int nbytes, int buffer) { return buffer == 0 ? XStoreBytes (d, bytes, nbytes) : 1; }
int XRotateBuffers (Display *, int) { return 1; }

int XGetInputFocus (Display *d, Window *focus, int *revert)
{ MQ_FWD (XGetInputFocus, d, d, focus, revert);
  Window w = PointerRoot;
  for (QWidget *f = QApplication::focusWidget (); f; f = f->parentWidget ())
    if (Widget xw = mq_from_qobject (f)) { w = mq_window_for (xw); break; }
  if (focus) *focus = w;
  if (revert) *revert = RevertToParent;
  return 1;
}

int XChangeActivePointerGrab (Display *, unsigned int, Cursor, Time) { return 1; }
} /* extern "C" */

/* ---------- Qt's style for toolkits' own drawing (include/mq_style.h) ---------- */
#include <QStyle>
#include <QStyleOption>
#include <QSlider>
#include <QTabBar>
#include <QApplication>
#include "mq_style.h"

static QPalette style_palette (long rgb, int kind)
{
  QPalette pal = QApplication::palette ();
  if (rgb >= 0) {
    QColor c ((QRgb) (0xff000000u | (unsigned) rgb));
    /* a toolkit colour that is the palette's own stays the style's */
    QPalette::ColorRole role = kind == MQ_STYLE_FIELD ? QPalette::Base
                             : kind == MQ_STYLE_BUTTON || kind == MQ_STYLE_TOOL_BUTTON ? QPalette::Button : QPalette::Window;
    if (c != pal.color (role)) {
      pal.setColor (role, c);
      if (role == QPalette::Button) pal.setColor (QPalette::Window, c);
    }
  }
  return pal;
}

extern "C" void mq_style_draw (Display *, Drawable d, GC gc, int kind, int state, int x, int y, int w, int h, long rgb)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  /* the style draws with what it is given: not the GC's colours */
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyle *st = QApplication::style ();
  QStyle::State s = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) s |= QStyle::State_Enabled;
  if (state & MQ_STYLE_SUNKEN) s |= QStyle::State_Sunken;
  else if (kind != MQ_STYLE_TOOL_BUTTON || (state & MQ_STYLE_RAISED)) s |= QStyle::State_Raised;
  if (state & MQ_STYLE_FOCUS) s |= QStyle::State_HasFocus;
  if (state & MQ_STYLE_HOVER) s |= QStyle::State_MouseOver;
  if (state & MQ_STYLE_PARTIAL) s |= QStyle::State_NoChange;
  else if (state & MQ_STYLE_ON) s |= QStyle::State_On; else s |= QStyle::State_Off;
  QRect r (x, y, w, h);
  QPalette pal = style_palette (rgb, kind);
  switch (kind) {
  case MQ_STYLE_BUTTON: {
    QStyleOptionButton o;
    o.rect = r; o.state = s; o.palette = pal;
    if (state & MQ_STYLE_DEFAULT) o.features |= QStyleOptionButton::DefaultButton;
    st->drawControl (QStyle::CE_PushButtonBevel, &o, &p, nullptr);
    if (state & MQ_STYLE_FOCUS) {
      QStyleOptionFocusRect f;
      f.rect = st->subElementRect (QStyle::SE_PushButtonFocusRect, &o, nullptr); f.state = s; f.palette = pal;
      st->drawPrimitive (QStyle::PE_FrameFocusRect, &f, &p, nullptr);
    }
    break;
  }
  case MQ_STYLE_TOOL_BUTTON: {
    QStyleOption o;
    o.rect = r; o.state = s | QStyle::State_AutoRaise; o.palette = pal;
    if (state & (MQ_STYLE_SUNKEN | MQ_STYLE_ON | MQ_STYLE_RAISED | MQ_STYLE_HOVER))
      st->drawPrimitive (QStyle::PE_PanelButtonTool, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_FIELD: {
    QStyleOptionFrame o;
    o.rect = r; o.state = s | QStyle::State_Sunken; o.palette = pal;
    o.lineWidth = st->pixelMetric (QStyle::PM_DefaultFrameWidth, &o, nullptr); o.midLineWidth = 0;
    p.fillRect (r.adjusted (1, 1, -1, -1), pal.color (state & MQ_STYLE_DISABLED ? QPalette::Disabled : QPalette::Active, QPalette::Base));
    st->drawPrimitive (QStyle::PE_FrameLineEdit, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_FRAME:
  case MQ_STYLE_GROUP_FRAME: {
    QStyleOptionFrame o;
    o.rect = r; o.state = s; o.palette = pal;
    o.lineWidth = 1; o.midLineWidth = 0;
    o.frameShape = QFrame::StyledPanel;
    st->drawPrimitive (kind == MQ_STYLE_GROUP_FRAME ? QStyle::PE_FrameGroupBox : QStyle::PE_Frame, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_PANEL:
    p.fillRect (r, pal.color (QPalette::Window));
    break;
  case MQ_STYLE_MENU_BAR: {
    QStyleOptionMenuItem o;
    o.rect = r; o.state = s; o.palette = pal; o.menuItemType = QStyleOptionMenuItem::EmptyArea;
    st->drawControl (QStyle::CE_MenuBarEmptyArea, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_FOCUS_RECT: {
    QStyleOptionFocusRect o;
    o.rect = r; o.state = s | QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange; o.palette = pal;
    o.backgroundColor = pal.color (QPalette::Window);
    st->drawPrimitive (QStyle::PE_FrameFocusRect, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_TOOLBAR_HANDLE:
  case MQ_STYLE_SEPARATOR: {
    QStyleOption o;
    o.rect = r; o.palette = pal;
    /* Qt's flag names the tool bar's orientation: a horizontal tool bar
       has a vertical grip and vertical separators */
    o.state = s | (r.height () > r.width () ? QStyle::State_Horizontal : QStyle::State_None);
    if (kind == MQ_STYLE_TOOLBAR_HANDLE)
      st->drawPrimitive (QStyle::PE_IndicatorToolBarHandle, &o, &p, nullptr);
    else
      st->drawPrimitive (QStyle::PE_IndicatorToolBarSeparator, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_MENU: {
    QStyleOptionMenuItem o;
    o.rect = r; o.state = s; o.palette = pal; o.menuItemType = QStyleOptionMenuItem::EmptyArea;
    st->drawPrimitive (QStyle::PE_PanelMenu, &o, &p, nullptr);
    QStyleOptionFrame f;
    f.rect = r; f.state = s; f.palette = pal;
    f.lineWidth = st->pixelMetric (QStyle::PM_MenuPanelWidth, &f, nullptr);
    st->drawPrimitive (QStyle::PE_FrameMenu, &f, &p, nullptr);
    break;
  }
  case MQ_STYLE_MENU_ITEM: {
    QStyleOptionMenuItem o;
    o.rect = r; o.palette = pal; o.menuItemType = QStyleOptionMenuItem::Normal;
    o.state = (s & ~(QStyle::State_Sunken | QStyle::State_On | QStyle::State_MouseOver)) | QStyle::State_Enabled;
    if (state & MQ_STYLE_DISABLED) o.state &= ~QStyle::State_Enabled;
    if (state & MQ_STYLE_ON) o.state |= QStyle::State_Selected;
    o.maxIconWidth = 0; o.reservedShortcutWidth = 0;
    p.fillRect (r, pal.color (QPalette::Window));
    st->drawControl (QStyle::CE_MenuItem, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_SIZE_GRIP:
  case MQ_STYLE_SIZE_GRIP_TOP_LEFT:
  case MQ_STYLE_SIZE_GRIP_TOP_RIGHT:
  case MQ_STYLE_SIZE_GRIP_BOTTOM_LEFT: {
    QStyleOptionSizeGrip o;
    o.rect = r; o.state = s; o.palette = pal;
    o.corner = kind == MQ_STYLE_SIZE_GRIP_TOP_LEFT ? Qt::TopLeftCorner
             : kind == MQ_STYLE_SIZE_GRIP_TOP_RIGHT ? Qt::TopRightCorner
             : kind == MQ_STYLE_SIZE_GRIP_BOTTOM_LEFT ? Qt::BottomLeftCorner : Qt::BottomRightCorner;
    st->drawControl (QStyle::CE_SizeGrip, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_DOCK_TITLE: {
    QStyleOptionDockWidget o;
    o.rect = r; o.state = s; o.palette = pal;
    st->drawControl (QStyle::CE_DockWidgetTitle, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_MDI_MINIMIZE:
  case MQ_STYLE_MDI_RESTORE:
  case MQ_STYLE_MDI_CLOSE: {
    QStyleOptionComplex o;
    o.rect = r; o.state = s; o.palette = pal;
    QStyle::SubControl sc = kind == MQ_STYLE_MDI_MINIMIZE ? QStyle::SC_MdiMinButton
                          : kind == MQ_STYLE_MDI_RESTORE ? QStyle::SC_MdiNormalButton : QStyle::SC_MdiCloseButton;
    o.subControls = sc;
    if (state & (MQ_STYLE_SUNKEN | MQ_STYLE_HOVER)) o.activeSubControls = sc;
    st->drawComplexControl (QStyle::CC_MdiControls, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_WINDOW_FRAME: {
    QStyleOptionFrame o;
    o.rect = r; o.state = s; o.palette = pal;
    o.lineWidth = st->pixelMetric (QStyle::PM_MdiSubWindowFrameWidth, nullptr, nullptr);
    st->drawPrimitive (QStyle::PE_FrameWindow, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_BRANCH: {
    QStyleOption o;
    o.rect = r; o.palette = pal;
    o.state = s | QStyle::State_Children | ((state & MQ_STYLE_ON) ? QStyle::State_Open : QStyle::State_None);
    st->drawPrimitive (QStyle::PE_IndicatorBranch, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_MENU_BAR_ITEM: {
    /* only the item: the bar behind it is the caller's (MQ_STYLE_MENU_BAR
       over the whole bar; per title, styles' bottom lines would break up) */
    QStyleOptionMenuItem o;
    o.rect = r; o.palette = pal; o.menuItemType = QStyleOptionMenuItem::Normal;
    o.state = s & ~(QStyle::State_Sunken | QStyle::State_On | QStyle::State_MouseOver);
    if (state & MQ_STYLE_ON) o.state |= QStyle::State_Selected | QStyle::State_Sunken;
    else if (state & MQ_STYLE_HOVER) o.state |= QStyle::State_Selected;
    if (state & (MQ_STYLE_ON | MQ_STYLE_HOVER)) {
      o.state |= QStyle::State_Enabled;
      st->drawControl (QStyle::CE_MenuBarItem, &o, &p, nullptr);
    }
    break;
  }
  case MQ_STYLE_CHECK:
  case MQ_STYLE_RADIO: {
    QStyleOptionButton o;
    o.rect = r; o.state = s; o.palette = pal;
    st->drawPrimitive (kind == MQ_STYLE_CHECK ? QStyle::PE_IndicatorCheckBox : QStyle::PE_IndicatorRadioButton, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_ARROW_UP:
  case MQ_STYLE_ARROW_DOWN:
  case MQ_STYLE_ARROW_LEFT:
  case MQ_STYLE_ARROW_RIGHT: {
    QStyleOption o;
    o.rect = r; o.state = s; o.palette = pal;
    static const QStyle::PrimitiveElement pe[] = { QStyle::PE_IndicatorArrowUp, QStyle::PE_IndicatorArrowDown,
                                                   QStyle::PE_IndicatorArrowLeft, QStyle::PE_IndicatorArrowRight };
    st->drawPrimitive (pe[kind - MQ_STYLE_ARROW_UP], &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_TAB_TOP:
  case MQ_STYLE_TAB_BOTTOM:
  case MQ_STYLE_TAB_LEFT:
  case MQ_STYLE_TAB_RIGHT: {
    QStyleOptionTab o;
    o.rect = r; o.palette = pal;
    o.state = s & ~(QStyle::State_On | QStyle::State_Off | QStyle::State_Sunken | QStyle::State_Raised);
    if (state & MQ_STYLE_ON) o.state |= QStyle::State_Selected;
    static const QTabBar::Shape shape[] = { QTabBar::RoundedNorth, QTabBar::RoundedSouth,
                                            QTabBar::RoundedWest, QTabBar::RoundedEast };
    o.shape = shape[kind - MQ_STYLE_TAB_TOP];
    o.position = QStyleOptionTab::Middle;
    st->drawControl (QStyle::CE_TabBarTabShape, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_TAB_PANE: {
    QStyleOptionTabWidgetFrame o;
    o.rect = r; o.state = s; o.palette = pal; o.lineWidth = 1;
    st->drawPrimitive (QStyle::PE_FrameTabWidget, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_HEADER: {
    QStyleOptionHeader o;
    o.rect = r; o.palette = pal; o.state = s;
    o.position = QStyleOptionHeader::Middle;
    st->drawControl (QStyle::CE_HeaderSection, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_COMBO: {
    QStyleOptionComboBox o;
    o.rect = QRect (0, 0, w, h); o.state = s; o.palette = pal; o.editable = false; o.frame = true;
    o.subControls = QStyle::SC_All;
    if (state & MQ_STYLE_SUNKEN) o.activeSubControls = QStyle::SC_ComboBoxArrow;
    p.translate (x, y);   /* complex controls lay out from (0, 0) */
    st->drawComplexControl (QStyle::CC_ComboBox, &o, &p, nullptr);
    break;
  }
  case MQ_STYLE_PROGRESS_GROOVE: {
    QStyleOptionProgressBar o;
    o.rect = r; o.state = s; o.palette = pal; o.minimum = 0; o.maximum = 100; o.progress = 0;
    st->drawControl (QStyle::CE_ProgressBarGroove, &o, &p, nullptr);
    break;
  }
  default: break;
  }
}

/* a scroll bar w x h at (0, 0) with the thumb where a toolkit has its own
 * (from the bar's start); also for MqButton's (mq_widgets.cpp) */
void mq_scrollbar_option (QStyleOptionSlider &o, int w, int h, int vertical, int thumb_pos, int thumb_len,
                          int pressed)
{
  o.rect = QRect (0, 0, w, h);
  o.orientation = vertical ? Qt::Vertical : Qt::Horizontal;
  o.state.setFlag (QStyle::State_Horizontal, !vertical);
  o.subControls = QStyle::SC_All;
  o.activeSubControls = QStyle::SC_None;
  /* pick range and page so that Qt's thumb is the toolkit's: in pixel
   * units of Qt's groove, page = thumb length, value = thumb offset */
  o.minimum = 0; o.maximum = 1; o.pageStep = 1; o.singleStep = 1; o.sliderPosition = o.sliderValue = 0;
  QRect groove = QApplication::style ()->subControlRect (QStyle::CC_ScrollBar, &o, QStyle::SC_ScrollBarGroove, nullptr);
  int glen = vertical ? groove.height () : groove.width ();
  int gstart = vertical ? groove.y () : groove.x ();
  int len = qBound (1, thumb_len, qMax (1, glen));
  int pos = qBound (0, thumb_pos - gstart, qMax (0, glen - len));
  o.maximum = qMax (0, glen - len);
  o.pageStep = len;
  o.sliderPosition = o.sliderValue = pos;
  if (o.maximum == 0) o.state &= ~QStyle::State_Enabled;
  switch (pressed) {
  case MQ_SCROLL_SUB_LINE: o.activeSubControls = QStyle::SC_ScrollBarSubLine; break;
  case MQ_SCROLL_ADD_LINE: o.activeSubControls = QStyle::SC_ScrollBarAddLine; break;
  case MQ_SCROLL_THUMB: o.activeSubControls = QStyle::SC_ScrollBarSlider; break;
  case MQ_SCROLL_SUB_PAGE: o.activeSubControls = QStyle::SC_ScrollBarSubPage; break;
  case MQ_SCROLL_ADD_PAGE: o.activeSubControls = QStyle::SC_ScrollBarAddPage; break;
  default: break;
  }
  if (pressed) o.state |= QStyle::State_Sunken;
}

extern "C" void mq_style_draw_scrollbar (Display *, Drawable d, GC gc, int x, int y, int w, int h,
                                         int vertical, int thumb_pos, int thumb_len, int pressed, int state)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyleOptionSlider o;
  /* Qt lays a scroll bar's parts out from (0, 0): draw it there */
  p.translate (x, y);
  o.palette = QApplication::palette ();
  o.state = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) o.state |= QStyle::State_Enabled;
  if (state & MQ_STYLE_HOVER) o.state |= QStyle::State_MouseOver;
  mq_scrollbar_option (o, w, h, vertical, thumb_pos, thumb_len, pressed);
  QApplication::style ()->drawComplexControl (QStyle::CC_ScrollBar, &o, &p, nullptr);
}

extern "C" void mq_style_draw_title_bar (Display *, Drawable d, GC gc, int x, int y, int w, int h,
                                         int state, int part, int px, int py, int pw, int ph)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyle *st = QApplication::style ();
  QStyleOptionTitleBar o;
  o.palette = QApplication::palette ();
  o.state = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) o.state |= QStyle::State_Enabled;
  if (state & MQ_STYLE_ON) o.state |= QStyle::State_Active, o.titleBarState |= QStyle::State_Active;   /* styles read it from here */
  o.palette.setCurrentColorGroup ((state & MQ_STYLE_ON) ? QPalette::Active : QPalette::Inactive);
  o.titleBarFlags = Qt::SubWindow;
  QStyle::SubControl sc = QStyle::SC_None;
  switch (part) {
  case MQ_TITLE_MENU: sc = QStyle::SC_TitleBarSysMenu; o.titleBarFlags |= Qt::WindowSystemMenuHint; break;
  case MQ_TITLE_MINIMIZE: sc = QStyle::SC_TitleBarMinButton; o.titleBarFlags |= Qt::WindowMinimizeButtonHint; break;
  case MQ_TITLE_MAXIMIZE: sc = QStyle::SC_TitleBarMaxButton; o.titleBarFlags |= Qt::WindowMaximizeButtonHint; break;
  case MQ_TITLE_RESTORE: sc = QStyle::SC_TitleBarNormalButton; o.titleBarFlags |= Qt::WindowMinimizeButtonHint;
    o.titleBarState |= Qt::WindowMinimized; break;
  case MQ_TITLE_CLOSE: sc = QStyle::SC_TitleBarCloseButton; o.titleBarFlags |= Qt::WindowSystemMenuHint; break;
  default: break;
  }
  /* the background: the whole bar, its label empty */
  o.rect = QRect (x, y, w, h);
  o.subControls = QStyle::SC_TitleBarLabel;
  st->drawComplexControl (QStyle::CC_TitleBar, &o, &p, nullptr);
  if (sc == QStyle::SC_None) return;
  /* the button: where Qt would put it, moved onto the toolkit's button;
     only the button is drawn, clipped to the toolkit's rectangle */
  QRect qb = st->subControlRect (QStyle::CC_TitleBar, &o, sc, nullptr);
  if (!qb.isValid ()) return;
  QPoint dlt = QRect (px, py, pw, ph).center () - qb.center ();
  p.setClipRect (QRect (px, py, pw, ph), Qt::IntersectClip);
  p.translate (dlt);
  o.subControls = sc;
  if (state & (MQ_STYLE_SUNKEN | MQ_STYLE_HOVER)) {
    o.activeSubControls = sc;
    if (state & MQ_STYLE_SUNKEN) o.state |= QStyle::State_Sunken;
    if (state & MQ_STYLE_HOVER) o.state |= QStyle::State_MouseOver;
  }
  /* styles paint the bar under the buttons too: keep only the button's
     own rectangle of this second pass */
  p.setClipRect (qb, Qt::IntersectClip);
  st->drawComplexControl (QStyle::CC_TitleBar, &o, &p, nullptr);
}

extern "C" void mq_style_draw_dial (Display *, Drawable d, GC gc, int x, int y, int w, int h,
                                    double angle, int state)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyleOptionSlider o;
  p.translate (x, y);
  o.rect = QRect (0, 0, w, h);
  o.palette = QApplication::palette ();
  o.state = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) o.state |= QStyle::State_Enabled;
  if (state & MQ_STYLE_HOVER) o.state |= QStyle::State_MouseOver;
  if (state & MQ_STYLE_FOCUS) o.state |= QStyle::State_HasFocus;
  o.subControls = QStyle::SC_DialGroove | QStyle::SC_DialHandle;
  /* Qt's (non-wrapping) dial points at 240 - 300 * position degrees
     counter-clockwise from east; straight down clockwise angle a is at
     270 - a, so position = (a - 30) / 300 */
  const int range = 10000;
  double pos = (angle - 30.0) / 300.0;
  if (pos < 0) pos = 0;
  if (pos > 1) pos = 1;
  o.minimum = 0; o.maximum = range; o.singleStep = 1; o.pageStep = range / 10;
  o.sliderPosition = o.sliderValue = qRound (pos * range);
  o.dialWrapping = false;
  if (state & MQ_STYLE_ON) {
    o.subControls |= QStyle::SC_DialTickmarks;
    o.tickInterval = range / 20;
    o.notchTarget = 3.75;
  }
  o.upsideDown = true;   /* QDial's own default: minimum at the left */
  QApplication::style ()->drawComplexControl (QStyle::CC_Dial, &o, &p, nullptr);
}

extern "C" void mq_style_draw_slider (Display *, Drawable d, GC gc, int x, int y, int w, int h,
                                      int vertical, int center, int ticks, int pressed, int state)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyle *st = QApplication::style ();
  QStyleOptionSlider o;
  p.translate (x, y);
  o.rect = QRect (0, 0, w, h);
  o.palette = QApplication::palette ();
  o.orientation = vertical ? Qt::Vertical : Qt::Horizontal;
  o.state = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) o.state |= QStyle::State_Enabled;
  if (state & MQ_STYLE_HOVER) o.state |= QStyle::State_MouseOver;
  if (state & MQ_STYLE_FOCUS) o.state |= QStyle::State_HasFocus;
  if (!vertical) o.state |= QStyle::State_Horizontal;
  o.subControls = QStyle::SC_SliderGroove | QStyle::SC_SliderHandle;
  o.tickPosition = ticks == 1 ? QSlider::TicksAbove : ticks == 2 ? QSlider::TicksBelow
                 : ticks == 3 ? QSlider::TicksBothSides : QSlider::NoTicks;
  if (ticks) o.subControls |= QStyle::SC_SliderTickmarks;
  /* where Qt puts the handle at both ends: place it so its centre is the
   * toolkit's */
  const int range = 10000;
  o.minimum = 0; o.maximum = range; o.singleStep = 1; o.pageStep = range / 10;
  o.tickInterval = range / 10;
  o.sliderPosition = o.sliderValue = 0;
  QRect h0 = st->subControlRect (QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, nullptr);
  o.sliderPosition = o.sliderValue = range;
  QRect h1 = st->subControlRect (QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, nullptr);
  /* Qt's vertical sliders run bottom to top unless upsideDown */
  if (vertical) o.upsideDown = true, o.sliderPosition = o.sliderValue = range,
                h1 = st->subControlRect (QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, nullptr),
                o.sliderPosition = o.sliderValue = 0,
                h0 = st->subControlRect (QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, nullptr);
  double c0 = vertical ? h0.center ().y () : h0.center ().x ();
  double c1 = vertical ? h1.center ().y () : h1.center ().x ();
  int v = c1 != c0 ? qRound ((center - c0) / (c1 - c0) * range) : 0;
  o.sliderPosition = o.sliderValue = qBound (0, v, range);
  if (pressed) { o.activeSubControls = QStyle::SC_SliderHandle; o.state |= QStyle::State_Sunken; }
  st->drawComplexControl (QStyle::CC_Slider, &o, &p, nullptr);
}

extern "C" void mq_style_draw_progress (Display *, Drawable d, GC gc, int x, int y, int w, int h,
                                        int vertical, int done, const char *text, int state)
{
  if (w <= 0 || h <= 0) return;
  mq_ensure_app ();
  GcPainter g (d, gc, true);
  if (!g.ok) return;
  QPainter &p = g.p;
  p.setCompositionMode (QPainter::CompositionMode_SourceOver);
  p.setRenderHint (QPainter::Antialiasing, true);
  p.setBrush (Qt::NoBrush);
  p.setPen (Qt::NoPen);
  QStyleOptionProgressBar o;
  o.palette = QApplication::palette ();
  o.state = QStyle::State_None;
  if (!(state & MQ_STYLE_DISABLED)) o.state |= QStyle::State_Enabled;
  if (!vertical) o.state |= QStyle::State_Horizontal;
  o.minimum = 0; o.maximum = 10000; o.progress = qBound (0, done, 10000);
  o.textVisible = text && *text;
  o.text = text ? QString::fromUtf8 (text) : QString ();
  o.textAlignment = Qt::AlignCenter;
  /* Qt draws vertical bars rotated: lay them out horizontally */
  if (vertical) {
    p.translate (x, y + h);
    p.rotate (-90);
    o.rect = QRect (0, 0, h, w);
    o.state |= QStyle::State_Horizontal;
  } else o.rect = QRect (x, y, w, h);
  QApplication::style ()->drawControl (QStyle::CE_ProgressBar, &o, &p, nullptr);
}

extern "C" void mq_style_combo_text_rect (int x, int y, int w, int h, int *rx, int *ry, int *rw, int *rh)
{
  mq_ensure_app ();
  QStyleOptionComboBox o;
  o.rect = QRect (0, 0, w, h); o.editable = false; o.frame = true;
  QRect r = QApplication::style ()->subControlRect (QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxEditField, nullptr);
  *rx = x + r.x (); *ry = y + r.y (); *rw = r.width (); *rh = r.height ();
}

extern "C" int mq_style_scrollbar_extent (void)
{
  mq_ensure_app ();
  return QApplication::style ()->pixelMetric (QStyle::PM_ScrollBarExtent);
}

extern "C" unsigned int mq_style_palette (int role)
{
  mq_ensure_app ();
  QPalette pal = QApplication::palette ();
  QColor c;
  switch (role) {
  case MQ_PALETTE_WINDOW: c = pal.color (QPalette::Window); break;
  case MQ_PALETTE_WINDOW_TEXT: c = pal.color (QPalette::WindowText); break;
  case MQ_PALETTE_BASE: c = pal.color (QPalette::Base); break;
  case MQ_PALETTE_TEXT: c = pal.color (QPalette::Text); break;
  case MQ_PALETTE_BUTTON: c = pal.color (QPalette::Button); break;
  case MQ_PALETTE_BUTTON_TEXT: c = pal.color (QPalette::ButtonText); break;
  case MQ_PALETTE_HIGHLIGHT: c = pal.color (QPalette::Highlight); break;
  case MQ_PALETTE_HIGHLIGHTED_TEXT: c = pal.color (QPalette::HighlightedText); break;
  case MQ_PALETTE_MID: c = pal.color (QPalette::Mid); break;
  case MQ_PALETTE_DARK: c = pal.color (QPalette::Dark); break;
  case MQ_PALETTE_LIGHT: c = pal.color (QPalette::Light); break;
  case MQ_PALETTE_TOOLTIP_BASE: c = pal.color (QPalette::ToolTipBase); break;
  case MQ_PALETTE_TOOLTIP_TEXT: c = pal.color (QPalette::ToolTipText); break;
  case MQ_PALETTE_DISABLED_TEXT: c = pal.color (QPalette::Disabled, QPalette::Text); break;
  default: c = Qt::black; break;
  }
  return c.rgb () & 0xffffff;
}

extern "C" int mq_style_font (char *family, int size)
{
  mq_ensure_app ();
  QFont f = QApplication::font ();
  if (family && size > 0) {
    QByteArray b = f.family ().toUtf8 ();
    snprintf (family, size, "%s", b.constData ());
  }
  return f.pointSize () > 0 ? f.pointSize () : 10;
}


