/*
 * Motif on Qt - Xt intrinsics: classes, widget lifecycle, values,
 * callbacks, shells, application start-up.
 * Licensed under the LGPL 2.1 or later; see LICENSE.LGPL.
 */
#include "private.h"
#include <clocale>

#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <unistd.h>

void mq_resources_init (const char *app_name, const char *app_class, String *fallback);
void mq_resources_from_db (Widget w, ArgList args, Cardinal n);
void mq_free_resources (Widget w);
void mq_free_part_gcs (Widget w);
void mq_parse_command_line (XrmOptionDescRec *opts, Cardinal n, int *argc, char **argv);
const char *mq_app_name ();
const char *mq_app_class ();
void mq_xlib_init ();
void mq_events_install (Widget w);

/* ======================================================================
 * Application context and display
 * ====================================================================== */
struct _XtAppStruct {
  String *fallback = nullptr;
  bool exit_flag = false;
  XtErrorHandler error_handler = nullptr, warning_handler = nullptr;
  XtErrorMsgHandler error_msg_handler = nullptr, warning_msg_handler = nullptr;
};

XtAppContext mq_app = nullptr;
static QList<Widget> s_shells;   /* top-level shells, for XtWindowToWidget & co. */

void mq_script_start ();

void mq_save_windows (const QString &shot)
{
  QList<QWidget *> wins;
  for (QWidget *t : QApplication::topLevelWidgets ())
    if (t->isVisible () && !qobject_cast<QMenu *> (t)) wins << t;
  for (QWidget *t : QApplication::topLevelWidgets ())
    if (t->isVisible () && qobject_cast<QMenu *> (t)) wins << t;   /* posted menus last */
  for (int i = 0; i < wins.size (); i++) {
    QString name = i == 0 ? shot : QString (shot).replace (".png", QString ("-%1.png").arg (i));
    wins[i]->grab ().save (name);
  }
}

void mq_dump_widgets ()
{
  std::function<void (QWidget *, int)> dump = [&] (QWidget *q, int depth) {
    Widget w = mq_from_qobject (q);
    bool own = w && mq_qw (w) == q;
    fprintf (stderr, "%*s%s %s%s %dx%d+%d+%d%s\n", depth * 2, "", q->metaObject ()->className (),
             own ? R (w)->name.constData () : "", own ? QByteArray (" (").append (R (w)->klass->class_name).append (")").constData () : "",
             q->width (), q->height (), q->x (), q->y (), q->isVisible () ? "" : " hidden");
    for (QObject *c : q->children ()) if (c->isWidgetType ()) dump (static_cast<QWidget *> (c), depth + 1);
  };
  for (QWidget *t : QApplication::topLevelWidgets ()) if (t->isVisible ()) dump (t, 0);
}

/* Is there a display to open? Where X has $DISPLAY, Qt needs a platform:
 * without one, Xt's answer applies (XtOpenDisplay fails) instead of Qt's
 * abort, so programs can still answer -version and the like. */
static bool display_available ()
{
#if defined (Q_OS_UNIX) && !defined (Q_OS_MACOS) && !defined (Q_OS_ANDROID)
  return QCoreApplication::instance () || qEnvironmentVariableIsSet ("QT_QPA_PLATFORM")
      || qEnvironmentVariableIsSet ("DISPLAY") || qEnvironmentVariableIsSet ("WAYLAND_DISPLAY");
#else
  return true;
#endif
}

static QHash<WidgetClass, MqClass *> &class_registry ();
static Widget shell_child (Widget shell);

void mq_ensure_app (int *argc, char **argv)
{
  if (!mq_app) {
    mq_app = new _XtAppStruct;
    /* the class records are complete now (static constructors ran) */
    for (WidgetClass c : class_registry ().keys ()) mq_motif_class_extension (c);
  }
  if (!QCoreApplication::instance () && !display_available ()) return;   /* an app context needs no display */
  if (!QCoreApplication::instance ()) {
    static int static_argc = 1;
    static char *static_argv[] = { (char *) "motif", nullptr };
    /* Qt (6.5 on) switches a C or Latin-1 locale to C.UTF-8 as it starts;
     * the program's text is in the locale it chose (Latin-1 bytes in the
     * C locale come back as they went in), so that one comes back */
    QByteArray ctype = setlocale (LC_CTYPE, nullptr);
    if (argc && argv) new QApplication (*argc, argv);
    else new QApplication (static_argc, static_argv);
    if (ctype != setlocale (LC_CTYPE, nullptr)) setlocale (LC_CTYPE, ctype.constData ());
    qApp->setQuitOnLastWindowClosed (false);
    /* Headless testing: MOTIFQT_AUTOQUIT=<ms> exits after that long, saving
     * the top-level windows to MOTIFQT_SCREENSHOT (a .png path) first. */
    bool ok = false;
    int ms = qEnvironmentVariableIntValue ("MOTIFQT_AUTOQUIT", &ok);
    if (ok) {
      QTimer::singleShot (ms, qApp, [] () {
        QString shot = qEnvironmentVariable ("MOTIFQT_SCREENSHOT");
        if (!shot.isEmpty ()) mq_save_windows (shot);
        if (qEnvironmentVariableIsSet ("MOTIFQT_DUMP")) mq_dump_widgets ();
        fflush (stdout);
        ::exit (0);
      });
    }
    mq_script_start ();
  }
  mq_xlib_init ();
}

/* ======================================================================
 * Class records for the Xt classes
 * ====================================================================== */
static QObject *shell_create (Widget w);
static void shell_place (Widget shell, Widget child);
static void shell_unplace (Widget shell, Widget child);
static void shell_apply (Widget w, const QByteArray &res);

/* The Xt classes, each with its genuine Xt class record (widgetClassRec,
 * compositeClassRec ...), which programs subclass. */
#define SHELLK (K_RECT | K_WIDGET | K_COMPOSITE | K_SHELL)
ObjectClassRec objectClassRec;
RectObjClassRec rectObjClassRec;
WidgetClassRec widgetClassRec;
CompositeClassRec compositeClassRec;
ConstraintClassRec constraintClassRec;
ShellClassRec shellClassRec;
OverrideShellClassRec overrideShellClassRec;
WMShellClassRec wmShellClassRec;
VendorShellClassRec vendorShellClassRec;
TransientShellClassRec transientShellClassRec;
TopLevelShellClassRec topLevelShellClassRec;
ApplicationShellClassRec applicationShellClassRec;
SessionShellClassRec sessionShellClassRec;

/* No extern "C" around these: each variable keeps the linkage of its
 * declaration in the vendored headers (C++ never mangles global variables). */
MQ_DEFINE_CLASS_XT (objectClass, object_rec, objectClassRec, "Object", nullptr, K_OBJECT, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (rectObjClass, rectobj_rec, rectObjClassRec, "RectObj", &object_rec, K_RECT, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (widgetClass, core_rec, widgetClassRec, "Core", &rectobj_rec, K_RECT | K_WIDGET, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
WidgetClass coreWidgetClass = (WidgetClass) &widgetClassRec;
MQ_DEFINE_CLASS_XT (compositeWidgetClass, composite_rec, compositeClassRec, "Composite", &core_rec, K_RECT | K_WIDGET | K_COMPOSITE,
                    nullptr, nullptr, nullptr, mq_place_default, mq_unplace_default, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (constraintWidgetClass, constraint_rec, constraintClassRec, "Constraint", &composite_rec, K_RECT | K_WIDGET | K_COMPOSITE | K_CONSTRAINT,
                    nullptr, nullptr, nullptr, mq_place_default, mq_unplace_default, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (shellWidgetClass, mq_shell_rec, shellClassRec, "Shell", &composite_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (overrideShellWidgetClass, override_shell_rec, overrideShellClassRec, "OverrideShell", &mq_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (wmShellWidgetClass, wm_shell_rec, wmShellClassRec, "WMShell", &mq_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (vendorShellWidgetClass, vendor_shell_rec, vendorShellClassRec, "VendorShell", &wm_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (transientShellWidgetClass, mq_transient_shell_rec, transientShellClassRec, "TransientShell", &vendor_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (topLevelShellWidgetClass, mq_toplevel_shell_rec, topLevelShellClassRec, "TopLevelShell", &vendor_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (applicationShellWidgetClass, mq_application_shell_rec, applicationShellClassRec, "ApplicationShell", &mq_toplevel_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MQ_DEFINE_CLASS_XT (sessionShellWidgetClass, session_shell_rec, sessionShellClassRec, "SessionShell", &mq_application_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MqXtClassRec xmDialogShellClassRec;   /* Motif's name: programs subclass it */
MQ_DEFINE_CLASS_XT (xmDialogShellWidgetClass, mq_dialog_shell_rec, xmDialogShellClassRec, "XmDialogShell", &mq_transient_shell_rec, SHELLK, shell_create, shell_apply, nullptr, shell_place, shell_unplace, nullptr, nullptr)
MqXtClassRec xmMenuShellClassRec;   /* Motif's name: programs subclass it */
MQ_DEFINE_CLASS_XT (xmMenuShellWidgetClass, mq_menu_shell_rec, xmMenuShellClassRec, "XmMenuShell", &override_shell_rec, SHELLK, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)

/* ======================================================================
 * Class registry, widget memory and the Xt instance fields
 * ====================================================================== */
static QHash<WidgetClass, MqClass *> &class_registry ()
{
  static QHash<WidgetClass, MqClass *> h;
  return h;
}

MqClass *mq_foreign_class (WidgetClass c);   /* xt_foreign.cpp */
void mq_foreign_initialize (Widget w, ArgList args, Cardinal n);
bool mq_foreign_store (Widget w, const char *name, XtArgVal v);
bool mq_foreign_fetch (Widget w, const char *name, XtArgVal dest);
void mq_foreign_get_values_hook (Widget w, ArgList args, Cardinal n);
void mq_foreign_callbacks_changed (Widget w, const char *name);
void *mq_foreign_set_values_begin (Widget w);
void mq_foreign_set_values_end (Widget w, void *snap, ArgList args, Cardinal n);
void mq_foreign_destroy (Widget w);
void mq_foreign_change_managed (Widget parent);
bool mq_foreign_configure (Widget w, Position x, Position y, Dimension width, Dimension height, Dimension bw);
XtGeometryResult mq_make_geometry_request (Widget w, XtWidgetGeometry *req, XtWidgetGeometry *reply);
bool mq_foreign_query_geometry (Widget w, XtWidgetGeometry *req, XtWidgetGeometry *pref, XtGeometryResult *res);
bool mq_is_foreign (Widget w);
bool mq_foreign_places_children (Widget parent);
void mq_foreign_constraint_initialize (Widget w, ArgList args, Cardinal n);

MqClass *mq_class (WidgetClass c)
{
  if (!c) return nullptr;
  auto it = class_registry ().constFind (c);
  if (it != class_registry ().constEnd ()) return it.value ();
  return mq_foreign_class (c);
}

void mq_register_class_record (WidgetClass c, MqClass *mc) { class_registry ().insert (c, mc); }

Cardinal mq_instance_size (unsigned kind)
{
  if (kind & K_GADGET) return sizeof (XmGadgetRec);
  if (kind & K_PRIMITIVE) return sizeof (XmPrimitiveRec);
  if (kind & K_MANAGER) return sizeof (XmManagerRec);
  if (kind & K_SHELL) return sizeof (SessionShellRec);
  if (kind & K_CONSTRAINT) return sizeof (ConstraintRec);
  if (kind & K_COMPOSITE) return sizeof (CompositeRec);
  if (kind & K_WIDGET) return sizeof (WidgetRec);
  if (kind & K_RECT) return sizeof (RectObjRec);
  return sizeof (ObjectRec);
}

/* class_inited flags as Xt keeps them (Object 0x01 ... TopLevelShell 0x80) */
static XtEnum class_flags (unsigned kind)
{
  XtEnum f = 0x01;
  if (kind & K_RECT) f |= 0x02;
  if (kind & K_WIDGET) f |= 0x04;
  if (kind & K_COMPOSITE) f |= 0x08;
  if (kind & K_CONSTRAINT) f |= 0x10;
  if (kind & K_SHELL) f |= 0x20;
  return f;
}

bool mq_foreign_places_children (Widget parent);

/* Our widgets draw themselves through Qt; programs may still call a class's
 * expose method directly (a composite redrawing its gadgets), so it exists. */
static void own_expose (Widget w, XEvent *, Region)
{
  /* a gadget in a program's own composite has no window, as in Motif: it is
   * drawn into the parent's window when the parent's expose asks for it */
  Widget p = w ? R (w)->parent : nullptr;
  if (!p || !(R (w)->klass->kind & K_GADGET) || !mq_foreign_places_children (p)) return;
  QWidget *q = mq_qw (w);
  Window win = mq_window_for (p);
  QImage *img = win ? mq_window_image (win, true) : nullptr;
  if (!q || !img || !w->core.width || !w->core.height) return;
  q->resize (w->core.width, w->core.height);
  q->ensurePolished ();
  QPainter painter (img);
  q->render (&painter, QPoint (w->core.x, w->core.y), QRegion (), QWidget::DrawChildren);
  painter.end ();
  mq_window_flush (win);
}

/* Programs' subclasses call their superclass's methods directly
 * ((*superclass->core_class.realize) (w, mask, attrs), the usual envelope):
 * our classes' methods do what Xt's would, as far as there is anything to do */
static void own_realize (Widget w, XtValueMask *, XSetWindowAttributes *) { mq_window_for (w); }
static void own_resize (Widget) {}

static void noop_child_proc (Widget) {}

void mq_register_class (MqClass *c, Cardinal widget_size)
{
  CoreClassPart &cc = c->xt->core_class;
  cc.expose = own_expose;
  if (c->kind & K_WIDGET) {
    cc.realize = own_realize;
    cc.resize = own_resize;
  }
  cc.superclass = c->superclass ? c->superclass->xt : nullptr;
  cc.class_name = (String) c->class_name;
  /* at least Motif's own record: programs read it and subclass it */
  cc.widget_size = qMax<Cardinal> (widget_size, mq_motif_record_size (c->class_name));
  cc.class_inited = class_flags (c->kind);
  /* XtIsWMShell / XtIsTopLevelShell test these bits */
  for (MqClass *k = c; k; k = k->superclass) {
    if (!strcmp (k->class_name, "WMShell")) cc.class_inited |= 0x40;
    if (!strcmp (k->class_name, "TopLevelShell")) cc.class_inited |= 0x80;
  }
  cc.version = XtVersion;
  cc.compress_motion = True;
  cc.compress_exposure = XtExposeCompressMaximal;
  cc.compress_enterleave = True;
  if (c->kind & K_CONSTRAINT)
    reinterpret_cast<ConstraintWidgetClass> (c->xt)->constraint_class.constraint_size = 256;   /* room for any constraint record */
  if (c->kind & K_COMPOSITE) {
    /* our records keep the children themselves: a class's insert_child and
     * delete_child chain up to these (Athena's Paned adds its grips) */
    CompositeClassPart &cp = reinterpret_cast<CompositeWidgetClass> (c->xt)->composite_class;
    if (!cp.insert_child) cp.insert_child = noop_child_proc;
    if (!cp.delete_child) cp.delete_child = noop_child_proc;
  }
  class_registry ().insert (c->xt, c);
}

Widget mq_alloc_widget (MqClass *klass)
{
  Cardinal size = qMax<Cardinal> (klass->xt->core_class.widget_size, mq_instance_size (klass->kind));
  char *block = (char *) calloc (1, MQ_HEADER + size + 64);
  new (block) MqRec;
  Widget w = reinterpret_cast<Widget> (block + MQ_HEADER);
  R (w)->klass = klass;
  w->core.self = w;
  w->core.widget_class = klass->xt;
  return w;
}

void mq_free_widget (Widget w)
{
  if (!w) return;
  free (w->core.constraints);
  if (!(R (w)->klass->kind & K_GADGET) && mq_is (w, xmLabelWidgetClass)) mq_free_label_record (w);
  R (w)->~MqRec ();
  free (reinterpret_cast<char *> (w) - MQ_HEADER);
}

void mq_sync_children (Widget w)
{
  MqRec *r = R (w);
  /* as in Xt, the arrays only change when children come or go: classes walk
   * composite.children while configuring them (XmLFolder) */
  auto same = [] (const QVector<Widget> &a, const QList<Widget> &b) {
    return a.size () == b.size () && std::equal (a.begin (), a.end (), b.begin ());
  };
  if (r->klass->kind & K_COMPOSITE) {
    if (!same (r->xt_children, r->children)) r->xt_children = QVector<Widget> (r->children.begin (), r->children.end ());
    auto *cw = reinterpret_cast<CompositeWidget> (w);
    cw->composite.children = r->xt_children.data ();
    cw->composite.num_children = r->xt_children.size ();
    cw->composite.num_slots = r->xt_children.size ();
  }
  if (r->klass->kind & K_WIDGET) {   /* popup_list is a Core field */
    if (!same (r->xt_popups, r->popups)) r->xt_popups = QVector<Widget> (r->popups.begin (), r->popups.end ());
    w->core.popup_list = r->xt_popups.data ();
    w->core.num_popups = r->xt_popups.size ();
  }
}

/* a widget's own GC (programs change its clip rectangles), its colours
   kept current */
static void set_gc (GC *gc, Pixel fg, Pixel bg)
{
  if (!*gc) {
    XGCValues v;
    v.foreground = fg;
    v.background = bg;
    *gc = XCreateGC (mq_display, DefaultRootWindow (mq_display), GCForeground | GCBackground, &v);
    return;
  }
  XSetForeground (mq_display, *gc, fg);
  XSetBackground (mq_display, *gc, bg);
}

void mq_sync_core (Widget w)
{
  MqRec *r = R (w);
  CorePart &c = w->core;
  c.parent = r->parent;              /* ObjectPart fields: every object has them */
  c.being_destroyed = r->destroying;
  if (!(r->klass->kind & K_RECT)) return;
  c.managed = r->managed;
  c.sensitive = r->sensitive;
  c.ancestor_sensitive = !r->parent || (r->parent->core.sensitive && r->parent->core.ancestor_sensitive);
  if (!(r->klass->kind & K_WIDGET) && !(r->klass->kind & K_GADGET)) return;
  /* geometry: from Qt once laid out; before that, the preferred size (what
   * an Xt widget's initialize leaves in core.width/height). Widgets placed
   * by a program's own composite keep what that class gave them. */
  bool foreign_geometry = r->klass->foreign || (r->parent && mq_foreign_places_children (r->parent));
  if (QWidget *qw = mq_qw (w); qw && !foreign_geometry) {
    if (qw->testAttribute (Qt::WA_Resized) || qw->isVisible ()) {
      c.width = qw->width ();
      c.height = qw->height ();
      if (!(r->klass->kind & K_SHELL)) { c.x = qw->x (); c.y = qw->y (); }
      else { c.x = qw->geometry ().x (); c.y = qw->geometry ().y (); }
    } else {
      QSize hint = qw->sizeHint ().expandedTo (qw->minimumSize ());
      if (hint.isValid ()) { c.width = hint.width (); c.height = hint.height (); }
    }
  } else if (foreign_geometry && (!r->klass->foreign || r->klass->create != mq_canvas_create) &&
             !(r->klass->foreign && (r->klass->kind & K_SHELL)) && (c.width == 0 || c.height == 0)) {
    /* our widget in a program's composite, or a program's subclass of one of
     * our Qt widgets (Xlt's BubbleButton): what our class's initialize would
     * have set, as Motif's Label does when no size was given */
    if (QWidget *q = mq_qw (w)) {
      QSize hint = q->sizeHint ();
      if (hint.isValid ()) {
        if (c.width == 0) c.width = hint.width ();
        if (c.height == 0) c.height = hint.height ();
      }
    }
  }
  if (!(r->klass->kind & K_WIDGET)) return;   /* gadgets: RectObj fields only */
  c.name = r->name.data ();
  c.window = r->window;
  c.screen = DefaultScreenOfDisplay (mq_display);
  c.depth = 24;
  c.colormap = DefaultColormap (mq_display, 0);
  if (const ResDef *d = mq_find_res (w, XmNbackground)) c.background_pixel = mq_get (w, d->name);
  c.mapped_when_managed = !mq_find_res (w, XmNmappedWhenManaged) || mq_getb (w, XmNmappedWhenManaged);
  c.visible = mq_qw (w) && mq_qw (w)->isVisible ();
  if (r->klass->kind & K_MANAGER) {
    XmManagerPart &m = reinterpret_cast<XmManagerWidget> (w)->manager;
    m.foreground = mq_get (w, XmNforeground);
    m.top_shadow_color = mq_get (w, XmNtopShadowColor);
    m.bottom_shadow_color = mq_get (w, XmNbottomShadowColor);
    m.highlight_color = mq_get (w, XmNhighlightColor);
    m.shadow_thickness = mq_geti (w, XmNshadowThickness);
    /* the GCs Motif's Manager initialize makes; program subclasses (Xbae's
       matrix) draw their shadows with them */
    set_gc (&m.background_GC, c.background_pixel, m.foreground);
    set_gc (&m.highlight_GC, m.highlight_color, c.background_pixel);
    set_gc (&m.top_shadow_GC, m.top_shadow_color, m.foreground);
    set_gc (&m.bottom_shadow_GC, m.bottom_shadow_color, m.foreground);
  } else if (r->klass->kind & K_PRIMITIVE) {
    XmPrimitivePart &p = reinterpret_cast<XmPrimitiveWidget> (w)->primitive;
    p.foreground = mq_get (w, XmNforeground);
    p.top_shadow_color = mq_get (w, XmNtopShadowColor);
    p.bottom_shadow_color = mq_get (w, XmNbottomShadowColor);
    p.highlight_color = mq_get (w, XmNhighlightColor);
    p.shadow_thickness = mq_geti (w, XmNshadowThickness);
    p.highlight_thickness = mq_geti (w, XmNhighlightThickness);
    set_gc (&p.highlight_GC, p.highlight_color, c.background_pixel);
    set_gc (&p.top_shadow_GC, p.top_shadow_color, p.foreground);
    set_gc (&p.bottom_shadow_GC, p.bottom_shadow_color, p.foreground);
  }
}

/* the Manager / Primitive GCs of a widget being destroyed */
void mq_free_part_gcs (Widget w)
{
  if (!w || !(R (w)->klass->kind & K_WIDGET)) return;
  GC *gcs[4] = {};
  if (R (w)->klass->kind & K_MANAGER) {
    XmManagerPart &m = reinterpret_cast<XmManagerWidget> (w)->manager;
    gcs[0] = &m.background_GC; gcs[1] = &m.highlight_GC; gcs[2] = &m.top_shadow_GC; gcs[3] = &m.bottom_shadow_GC;
  } else if (R (w)->klass->kind & K_PRIMITIVE) {
    XmPrimitivePart &p = reinterpret_cast<XmPrimitiveWidget> (w)->primitive;
    gcs[0] = &p.highlight_GC; gcs[1] = &p.top_shadow_GC; gcs[2] = &p.bottom_shadow_GC;
  }
  for (GC *g : gcs)
    if (g && *g) { XFreeGC (mq_display, *g); *g = nullptr; }
}

/* ======================================================================
 * Helpers
 * ====================================================================== */
QWidget *mq_qw (Widget w) { return w ? qobject_cast<QWidget *> (R (w)->obj.data ()) : nullptr; }
QAction *mq_action (Widget w) { return w ? qobject_cast<QAction *> (R (w)->obj.data ()) : nullptr; }
QWidget *mq_content (Widget w) { return w ? (R (w)->content ? R (w)->content.data () : mq_qw (w)) : nullptr; }

Widget mq_from_qobject (QObject *o)
{
  for (; o; o = o->parent ()) {
    QVariant v = o->property ("_mq_widget");
    if (v.isValid ()) return static_cast<Widget> (v.value<void *> ());
  }
  return nullptr;
}

bool mq_is (Widget w, WidgetClass c)
{
  if (!w || !c) return false;
  for (MqClass *k = R (w)->klass; k; k = k->superclass)
    if (k->xt == c) return true;
  return false;
}

bool mq_kind (Widget w, unsigned kind) { return w && (R (w)->klass->kind & kind) == kind; }

Widget mq_shell_of (Widget w)
{
  while (w && !(R (w)->klass->kind & K_SHELL)) w = R (w)->parent;
  return w;
}

void mq_call (Widget w, const char *callback, XtPointer call_data)
{
  if (!w || R (w)->destroying) return;
  auto it = R (w)->callbacks.constFind (callback);
  if (it == R (w)->callbacks.constEnd ()) return;
  QList<XtCallbackRec> list = it.value ();   /* copy: callbacks may change the list */
  for (const XtCallbackRec &r : list) {
    r.callback (w, r.closure, call_data);
    if (R (w)->destroying) break;
  }
}

bool mq_has_callbacks (Widget w, const char *callback)
{
  return w && !R (w)->callbacks.value (callback).isEmpty ();
}

/* ======================================================================
 * Visibility and placement
 * ====================================================================== */
/* gadgets (RectObj) have no mappedWhenManaged: they are always mapped */
static bool mapped (Widget w) { return !mq_find_res (w, XmNmappedWhenManaged) || mq_getb (w, XmNmappedWhenManaged); }

void mq_sync_visible (Widget w)
{
  if (!w) return;
  if (QAction *a = mq_action (w)) { a->setVisible (R (w)->managed && mapped (w)); return; }
  QWidget *qw = mq_qw (w);
  if (!qw) return;
  if (R (w)->klass->kind & K_SHELL) return;   /* shells are shown by realize/popup */
  if ((R (w)->klass->kind & K_GADGET) && mq_foreign_places_children (R (w)->parent)) { qw->hide (); return; }   /* drawn by the parent */
  bool vis = R (w)->managed && mapped (w);
  if (!qw->parentWidget () && vis) return;   /* not placed yet */
  if (qobject_cast<QStackedWidget *> (qw->parentWidget ())) return;   /* pages: the stack decides */
  qw->setVisible (vis);
}

void mq_apply_size (Widget w)
{
  QWidget *qw = mq_qw (w);
  if (!qw) return;
  int width = mq_isset (w, XmNwidth) ? mq_geti (w, XmNwidth) : 0;
  int height = mq_isset (w, XmNheight) ? mq_geti (w, XmNheight) : 0;
  if (R (w)->klass->kind & K_SHELL) {
    if (width > 0 || height > 0) qw->resize (width > 0 ? width : qw->width (), height > 0 ? height : qw->height ());
    return;
  }
  /* A requested size is a minimum in Qt terms: attachments may still stretch it. */
  qw->setMinimumSize (qMax (width, qw->minimumWidth () > 0 && !width ? qw->minimumWidth () : width),
                      qMax (height, qw->minimumHeight () > 0 && !height ? qw->minimumHeight () : height));
  if (width > 0 || height > 0) qw->updateGeometry ();
}

void mq_place_default (Widget parent, Widget child)
{
  QWidget *pw = mq_content (parent), *cw = mq_qw (child);
  if (!pw || !cw) return;
  if (!pw->layout ()) {
    auto *l = new QVBoxLayout (pw);
    l->setContentsMargins (0, 0, 0, 0);
    l->setSpacing (0);
  }
  if (cw->parentWidget () != pw) cw->setParent (pw);
  if (pw->layout ()->indexOf (cw) < 0) pw->layout ()->addWidget (cw);
}

void mq_unplace_default (Widget parent, Widget child)
{
  QWidget *pw = mq_content (parent), *cw = mq_qw (child);
  if (cw) cw->hide ();
  if (pw && cw && pw->layout ()) pw->layout ()->removeWidget (cw);
}

void mq_relayout (Widget manager)
{
  if (manager && R (manager)->klass->relayout) R (manager)->klass->relayout (manager);
}

/* ======================================================================
 * Shells
 * ====================================================================== */
static QList<QPair<Widget, QPair<Atom, XtCallbackRec>>> s_wm_protocols;

class MqShellWidget : public QWidget {
public:
  Widget shell = nullptr;
  explicit MqShellWidget (Qt::WindowFlags f) : QWidget (nullptr, f) {}
protected:
  void closeEvent (QCloseEvent *e) override;
};

class MqDialogWidget : public QDialog {
public:
  Widget shell = nullptr;
protected:
  void closeEvent (QCloseEvent *e) override;
  void reject () override { close (); }
};

static void shell_close_request (Widget shell, QCloseEvent *e)
{
  e->ignore ();
  if (!shell) return;
  /* WM_DELETE_WINDOW protocol callbacks first (XmAddWMProtocolCallback) */
  Atom del = XInternAtom (mq_display, "WM_DELETE_WINDOW", False);
  XmAnyCallbackStruct cbs { XmCR_PROTOCOLS, nullptr };
  for (auto &p : QList<QPair<Widget, QPair<Atom, XtCallbackRec>>> (s_wm_protocols))
    if (p.first == shell && p.second.first == del) p.second.second.callback (shell, p.second.second.closure, &cbs);
  if (R (shell)->destroying) return;
  unsigned char response = XmDESTROY;
  if (mq_find_res (shell, XmNdeleteResponse)) response = (unsigned char) mq_geti (shell, XmNdeleteResponse);
  if (response == XmDESTROY) {
    bool app_shell = mq_is (shell, applicationShellWidgetClass) || (!R (shell)->parent && !R (shell)->is_popup);
    if (mq_is (shell, xmDialogShellWidgetClass)) {
      for (Widget c : R (shell)->children) if (R (c)->managed) XtUnmanageChild (c);   /* Motif unmanages the dialog */
    } else {
      XtDestroyWidget (shell);
      if (app_shell) { fflush (stdout); exit (0); }
    }
  } else if (response == XmUNMAP) {
    if (mq_is (shell, xmDialogShellWidgetClass)) {
      for (Widget c : R (shell)->children) if (R (c)->managed) XtUnmanageChild (c);
    } else {
      XtPopdown (shell);
      if (QWidget *qw = mq_qw (shell)) qw->hide ();
    }
  }
}

void MqShellWidget::closeEvent (QCloseEvent *e) { shell_close_request (shell, e); }
void MqDialogWidget::closeEvent (QCloseEvent *e) { shell_close_request (shell, e); }

static QObject *shell_create (Widget w)
{
  QWidget *win;
  /* a program's override shell that draws itself (Athena's SimpleMenu
   * draws its entries): a drawing canvas as a frameless window */
  XtExposeProc expose = w->core.widget_class->core_class.expose;
  if (R (w)->klass->foreign && expose && expose != own_expose && mq_is (w, overrideShellWidgetClass)) {
    auto *c = static_cast<QWidget *> (mq_canvas_create (w));
    c->setWindowFlags (Qt::ToolTip | Qt::FramelessWindowHint);
    c->setProperty ("_mq_drawn_shell", true);
    return c;
  }
  if (mq_is (w, xmDialogShellWidgetClass)) {
    auto *d = new MqDialogWidget;
    d->shell = w;
    win = d;
  } else if (mq_is (w, overrideShellWidgetClass)) {
    auto *s = new MqShellWidget (Qt::ToolTip | Qt::FramelessWindowHint);
    s->shell = w;
    win = s;
  } else {
    auto *s = new MqShellWidget (Qt::Window);
    s->shell = w;
    win = s;
  }
  auto *l = new QVBoxLayout (win);
  l->setContentsMargins (0, 0, 0, 0);
  l->setSpacing (0);
  return win;
}

static void shell_apply (Widget w, const QByteArray &res)
{
  QWidget *qw = mq_qw (w);
  if (!qw) return;
  bool all = res.isEmpty ();
  if (all || res == XmNtitle) {
    QString t = mq_gets (w, XmNtitle);
    if (t.isEmpty () && !R (w)->parent) t = QString::fromLocal8Bit (R (w)->name);
    if (!t.isEmpty ()) qw->setWindowTitle (t);
  }
  if (all || res == XmNwidth || res == XmNheight) mq_apply_size (w);
  if ((all || res == XmNx || res == XmNy) && (mq_isset (w, XmNx) || mq_isset (w, XmNy)))
    qw->move (mq_geti (w, XmNx), mq_geti (w, XmNy));
  if (all || res == XmNgeometry) {
    QString g = mq_gets (w, XmNgeometry);
    if (!g.isEmpty ()) {
      int x, y;
      unsigned int gw, gh;
      int flags = XParseGeometry (g.toLocal8Bit ().constData (), &x, &y, &gw, &gh);
      if ((flags & WidthValue) && (flags & HeightValue)) qw->resize (gw, gh);
      if ((flags & XValue) && (flags & YValue)) qw->move (x, y);
    }
  }
  if (all || res == XmNminWidth || res == XmNminHeight) {
    int mw = mq_geti (w, XmNminWidth), mh = mq_geti (w, XmNminHeight);
    if (mw > 0 || mh > 0) qw->setMinimumSize (qMax (mw, 0), qMax (mh, 0));
  }
  if (all || res == XmNallowShellResize) { /* Qt windows always follow their content */ }
}

extern "C" {   /* their definitions are in an extern "C" block */
static void change_managed_rec (Widget w);
static void realize_rec (Widget w);
}

static void shell_place (Widget shell, Widget child)
{
  QWidget *win = mq_qw (shell), *cw = mq_qw (child);
  if (!win || !cw) return;
  cw->setParent (win);
  if (win->layout ()->indexOf (cw) < 0) win->layout ()->addWidget (cw);
  cw->setVisible (true);
  /* Managing the child of a dialog shell pops the dialog up (Motif's rule). */
  if (mq_is (shell, xmDialogShellWidgetClass) && R (shell)->realized) mq_popup_shell (shell, true);
  else if (mq_is (shell, xmDialogShellWidgetClass) && R (shell)->parent) {
    /* realized as XtRealizeWidget does it: the children's change_managed
       first (program composites decide what they show), then realize */
    change_managed_rec (shell);
    realize_rec (shell);
    mq_popup_shell (shell, true);
  }
}

static void shell_unplace (Widget shell, Widget child)
{
  if (QWidget *cw = mq_qw (child)) cw->hide ();
  if (mq_is (shell, xmDialogShellWidgetClass)) {
    bool any = false;
    for (Widget c : R (shell)->children) if (R (c)->managed && c != child) any = true;
    if (!any) mq_popup_shell (shell, false);
  }
}

/* A shell takes its content's preferred size, like Motif; QWidget::adjustSize
 * would cap it at 2/3 of the screen. */
static void size_to_content (QWidget *win)
{
  if (win->layout ()) win->layout ()->activate ();
  QSize s = win->sizeHint ().expandedTo (win->minimumSizeHint ()).expandedTo (win->minimumSize ());
  if (QScreen *scr = win->screen ()) s = s.boundedTo (scr->availableGeometry ().size ());
  if (s.isValid ()) win->resize (s);
}

void mq_popup_shell (Widget shell, bool up)
{
  QWidget *win = mq_qw (shell);
  if (!win) return;
  if (up) {
    if (R (shell)->popped_up && win->isVisible ()) { win->raise (); return; }
    R (shell)->popped_up = true;
    if (mq_is (shell, xmDialogShellWidgetClass)) {
      Widget box = shell_child (shell);
      unsigned char style = box && mq_find_res (box, XmNdialogStyle) ? (unsigned char) mq_geti (box, XmNdialogStyle) : XmDIALOG_MODELESS;
      win->setWindowModality (style == XmDIALOG_FULL_APPLICATION_MODAL || style == XmDIALOG_PRIMARY_APPLICATION_MODAL ||
                              style == XmDIALOG_APPLICATION_MODAL || style == XmDIALOG_SYSTEM_MODAL ? Qt::ApplicationModal : Qt::NonModal);
      if (box) {
        QString title = mq_gets (box, XmNdialogTitle);
        if (!title.isEmpty ()) win->setWindowTitle (title);
        else if (mq_gets (shell, XmNtitle).isEmpty ()) win->setWindowTitle (QString::fromLocal8Bit (R (box)->name));
      }
    }
    /* a program's shell class sizes itself (Athena's SimpleMenu: its entries
     * are objects, not Qt widgets) */
    if (R (shell)->klass->foreign && shell->core.width && shell->core.height) win->resize (shell->core.width, shell->core.height);
    else size_to_content (win);
    mq_apply_size (shell);
    /* center transient windows over their owner, like mwm does for dialogs */
    Widget owner = R (shell)->parent ? mq_shell_of (R (shell)->parent) : nullptr;
    if (owner && mq_qw (owner) && !mq_isset (shell, XmNx)) {
      QRect r = mq_qw (owner)->frameGeometry ();
      win->move (r.center () - QPoint (win->width () / 2, win->height () / 2));
    }
    win->show ();
    win->raise ();
    /* XmNinitialFocus of the dialog's manager */
    if (shell_child (shell) && mq_find_res (shell_child (shell), XmNinitialFocus))
      if (Widget f = (Widget) mq_get (shell_child (shell), XmNinitialFocus))
        if (QWidget *fq = mq_qw (f)) fq->setFocus (Qt::OtherFocusReason);
    mq_call (shell, XmNpopupCallback, nullptr);
  } else {
    if (!R (shell)->popped_up && !win->isVisible ()) return;
    R (shell)->popped_up = false;
    win->hide ();
    mq_call (shell, XmNpopdownCallback, nullptr);
  }
}

/* ======================================================================
 * Widget creation and destruction
 * ====================================================================== */
struct TypedArg { QByteArray name; QByteArray type; XtArgVal value; int size; };
struct ArgCollection { QVector<Arg> args; QList<TypedArg> typed; };

struct _XtVarArgsListRec { ArgCollection c; };

static void collect_va (va_list *ap, ArgCollection &c)
{
  for (char *name = va_arg (*ap, char *); name; name = va_arg (*ap, char *)) {
    if (!strcmp (name, XtVaTypedArg)) {
      TypedArg t;
      t.name = va_arg (*ap, char *);
      t.type = va_arg (*ap, char *);
      t.value = va_arg (*ap, XtArgVal);
      t.size = va_arg (*ap, int);
      c.typed.append (t);
    } else if (!strcmp (name, XtVaNestedList)) {
      auto *nested = (struct _XtVarArgsListRec *) va_arg (*ap, XtPointer);
      if (nested) { c.args += nested->c.args; c.typed += nested->c.typed; }
    } else {
      c.args.append ({ name, va_arg (*ap, XtArgVal) });
    }
  }
}

/* Resolve typed args against the widget's resource types. */
static void resolve_typed (Widget w, ArgCollection &c, QList<XtArgVal> &to_free)
{
  for (const TypedArg &t : c.typed) {
    const ResDef *d = mq_find_res (w, t.name.constData ());
    if (!d) continue;
    if (t.type == d->rtype) { c.args.append ({ (char *) t.name.constData (), t.value }); continue; }
    if (t.type == XmRString) {
      XtArgVal v = 0;
      if (mq_convert (w, d, (const char *) t.value, &v)) {
        c.args.append ({ (char *) t.name.constData (), v });
        if (!strcmp (d->rtype, XmRXmString)) to_free << v;
      }
    } else {
      c.args.append ({ (char *) t.name.constData (), t.value });
    }
  }
}

static void apply_args (Widget w, ArgList args, Cardinal n, bool initial)
{
  QList<QByteArray> changed;
  bool constraints_changed = false;
  void *snap = initial ? nullptr : mq_foreign_set_values_begin (w);
  for (Cardinal i = 0; i < n; i++) {
    bool constraint = false;
    const ResDef *d = mq_find_res (w, args[i].name, &constraint);
    if (!d && !initial && mq_foreign_store (w, args[i].name, args[i].value)) continue;
    if (!d) {
      /* Xt ignores resources the class does not have, unless it forwards them */
      for (MqClass *k = R (w)->klass; k; k = k->superclass)
        if (k->set_other) {
          if (initial) R (w)->deferred.append ({ QByteArray (args[i].name), args[i].value });
          else k->set_other (w, args[i].name, args[i].value);
          break;
        }
      continue;
    }
    mq_store (w, d, args[i].value);
    if (constraint) constraints_changed = true;
    changed << QByteArray (args[i].name);
  }
  if (initial) return;
  /* as Xt, the new geometry is in the record when the class's set_values
   * runs, and a change goes to the parent's geometry manager after it
   * (Athena's Form reads core sizes: xmessage sizes its text before realize) */
  if (snap)
    for (Cardinal i = 0; i < n; i++) {
      const char *a = args[i].name;
      if (!strcmp (a, XmNwidth)) w->core.width = (Dimension) args[i].value;
      else if (!strcmp (a, XmNheight)) w->core.height = (Dimension) args[i].value;
      else if (!strcmp (a, XmNx)) w->core.x = (Position) args[i].value;
      else if (!strcmp (a, XmNy)) w->core.y = (Position) args[i].value;
      else if (!strcmp (a, XmNborderWidth)) w->core.border_width = (Dimension) args[i].value;
    }
  if (!R (w)->obj) { mq_foreign_set_values_end (w, snap, args, n); return; }
  for (MqClass *k = R (w)->klass; k; k = k->superclass)
    if (k->apply) { for (const QByteArray &r : changed) k->apply (w, r); break; }
  if (changed.contains (XmNsensitive)) XtSetSensitive (w, mq_getb (w, XmNsensitive));
  if (changed.contains (XmNmappedWhenManaged)) mq_sync_visible (w);
  if ((changed.contains (XmNwidth) || changed.contains (XmNheight)) && !(R (w)->klass->kind & K_SHELL)) mq_apply_size (w);
  if (changed.contains (XmNtranslations)) XtOverrideTranslations (w, (XtTranslations) mq_get (w, XmNtranslations));
  if (constraints_changed && R (w)->parent) mq_relayout (R (w)->parent);
  mq_sync_core (w);
  mq_foreign_set_values_end (w, snap, args, n);
}

/* Athena's VendorShell extension (src/xaw/Vendor.c): its input method
 * support hangs off every vendor shell. Weak: only programs that use the
 * Athena text widgets link it in */
extern "C" {
extern WidgetClass xawvendorShellExtWidgetClass __attribute__ ((weak));
void _XawImRealize (Widget) __attribute__ ((weak));
}

static bool is_vendor_shell (MqClass *k)
{
  for (; k; k = k->superclass)
    if (!strcmp (k->class_name, "VendorShell")) return true;
  return false;
}

/* a shell's widget child (not an extension object such as Athena's) */
static Widget shell_child (Widget shell)
{
  for (Widget c : R (shell)->children)
    if (R (c)->klass->kind & (K_WIDGET | K_GADGET)) return c;
  return nullptr;
}

static Widget create_widget (const char *name, WidgetClass xt_class, Widget parent, ArgList args, Cardinal n, bool popup,
                             const QList<TypedArg> &typed = {})
{
  mq_ensure_app ();
  MqClass *klass = mq_class (xt_class);
  Widget w = mq_alloc_widget (klass);
  R (w)->name = name ? QByteArray (name) : QByteArray ();
  R (w)->parent = parent;
  R (w)->is_popup = popup;
  w->core.xrm_name = XrmStringToQuark (R (w)->name.constData ());
  if (parent) {
    (popup ? R (parent)->popups : R (parent)->children).append (w);
    mq_sync_children (parent);
    /* a constraint parent gives the child a constraint record */
    if (!popup && (R (parent)->klass->kind & K_CONSTRAINT)) {
      Cardinal size = reinterpret_cast<ConstraintWidgetClass> (parent->core.widget_class)->constraint_class.constraint_size;
      w->core.constraints = calloc (1, qMax<Cardinal> (size, 16));
    }
  }
  if (klass->kind & K_SHELL && !parent) s_shells.append (w);
  mq_sync_core (w);

  /* resources: defaults < database < arguments */
  mq_resources_from_db (w, args, n);
  ArgCollection c;
  for (Cardinal i = 0; i < n; i++) c.args.append (args[i]);
  c.typed = typed;
  QList<XtArgVal> to_free;
  resolve_typed (w, c, to_free);
  apply_args (w, c.args.data (), c.args.size (), true);
  for (XtArgVal v : to_free) XmStringFree ((XmString) v);

  /* the Qt side */
  for (MqClass *k = klass; k && !R (w)->obj; k = k->superclass)
    if (k->create) { R (w)->obj = k->create (w); break; }
  if (!R (w)->obj && (klass->kind & K_WIDGET) && !(klass->kind & K_SHELL) && !mq_is (w, xmMenuShellWidgetClass)) {
    R (w)->obj = mq_canvas_create (w);   /* plain Core/Composite widgets: Xlib drawing surface */
  }
  if (R (w)->obj) {
    R (w)->obj->setProperty ("_mq_widget", QVariant::fromValue ((void *) w));
    if (QWidget *qw = mq_qw (w)) {
      qw->setObjectName (QString::fromLocal8Bit (R (w)->name));
      if (!(klass->kind & K_SHELL)) qw->hide ();
    }
    mq_events_install (w);
  }
  for (MqClass *k = klass; k; k = k->superclass)
    if (k->apply) { k->apply (w, QByteArray ()); break; }
  if (!mq_getb (w, XmNsensitive)) XtSetSensitive (w, False);
  if (!(klass->kind & K_SHELL)) mq_apply_size (w);
  if (mq_get (w, XmNtranslations)) XtOverrideTranslations (w, (XtTranslations) mq_get (w, XmNtranslations));
  for (MqClass *k = klass; k; k = k->superclass)
    if (k->initialize) { k->initialize (w); break; }
  if (!R (w)->deferred.isEmpty ())
    for (MqClass *k = klass; k; k = k->superclass)
      if (k->set_other) {
        for (auto &a : R (w)->deferred) k->set_other (w, a.first.constData (), a.second);
        break;
      }
  R (w)->deferred.clear ();
  mq_sync_core (w);
  mq_sync_children (w);
  if (klass->foreign && (klass->kind & (K_WIDGET | K_GADGET))) {
    /* Core's geometry from the arguments and resources, before the class's
     * initialize: Athena's Label sizes itself to its text only when no
     * width was given */
    if (mq_isset (w, XmNwidth)) w->core.width = (Dimension) mq_geti (w, XmNwidth);
    if (mq_isset (w, XmNheight)) w->core.height = (Dimension) mq_geti (w, XmNheight);
    if (mq_isset (w, XmNx)) w->core.x = (Position) mq_geti (w, XmNx);
    if (mq_isset (w, XmNy)) w->core.y = (Position) mq_geti (w, XmNy);
    if (mq_isset (w, XmNborderWidth)) w->core.border_width = (Dimension) mq_geti (w, XmNborderWidth);
  }
  if (klass->foreign) mq_foreign_initialize (w, args, n);
  if (parent && !popup && R (parent)->klass->foreign) mq_foreign_constraint_initialize (w, args, n);
  /* as Xt does once the child is initialized: the parent's insert_child
   * (the children list is ours already) */
  if (parent && !popup && R (parent)->klass->foreign && (R (parent)->klass->kind & K_COMPOSITE))
    if (XtWidgetProc ic = reinterpret_cast<CompositeWidgetClass> (parent->core.widget_class)->composite_class.insert_child) ic (w);
  /* a child of a widget that is not a composite (Athena's Text makes its
   * scroll bars so, and realizes and maps them itself): its window is
   * inside its parent's, where the parent puts it */
  if (parent && !popup && (klass->kind & K_WIDGET) && !(klass->kind & K_SHELL) &&
      (R (parent)->klass->kind & K_WIDGET) && !(R (parent)->klass->kind & K_COMPOSITE))
    if (QWidget *qw = mq_qw (w), *pw = mq_qw (parent); qw && pw) {
      qw->setParent (pw);
      qw->setGeometry (w->core.x, w->core.y, qMax<int> (1, w->core.width), qMax<int> (1, w->core.height));
      qw->hide ();
    }
  if ((klass->kind & K_SHELL) && is_vendor_shell (klass) && &xawvendorShellExtWidgetClass && xawvendorShellExtWidgetClass)
    XtCreateWidget ("shellext", xawvendorShellExtWidgetClass, w, nullptr, 0);
  return w;
}

static void destroy_rec (Widget w)
{
  R (w)->destroying = true;
  for (Widget c : QList<Widget> (R (w)->children)) destroy_rec (c);
  for (Widget p : QList<Widget> (R (w)->popups)) destroy_rec (p);
  mq_call (w, XmNdestroyCallback, nullptr);
  mq_foreign_destroy (w);
}

static void free_rec (Widget w)
{
  for (Widget c : QList<Widget> (R (w)->children)) free_rec (c);
  for (Widget p : QList<Widget> (R (w)->popups)) free_rec (p);
  /* the Qt object goes later (deleteLater): events posted before then
   * must not reach this record */
  if (R (w)->bridge) R (w)->bridge->widget = nullptr;
  if (R (w)->window) XDestroyWindow (mq_display, R (w)->window);   /* the window id names this record */
  if (R (w)->obj) {
    R (w)->obj->setProperty ("_mq_widget", QVariant ());
    if (QWidget *qw = mq_qw (w)) qw->hide ();
    R (w)->obj->deleteLater ();
  }
  for (int i = s_wm_protocols.size () - 1; i >= 0; i--)
    if (s_wm_protocols[i].first == w) s_wm_protocols.removeAt (i);
  s_shells.removeAll (w);
  mq_free_part_gcs (w);
  mq_free_resources (w);
  if (R (w)->ext_free) R (w)->ext_free (R (w)->ext);
  mq_free_widget (w);
}

/* ======================================================================
 * Public API
 * ====================================================================== */
extern "C" {

/* ---------- memory ---------- */
char *XtMalloc (Cardinal size) { void *p = malloc (size ? size : 1); if (!p) abort (); return (char *) p; }
char *XtCalloc (Cardinal num, Cardinal size) { void *p = calloc (num ? num : 1, size ? size : 1); if (!p) abort (); return (char *) p; }
char *XtRealloc (char *ptr, Cardinal size) { void *p = realloc (ptr, size ? size : 1); if (!p) abort (); return (char *) p; }
void XtFree (char *ptr) { free (ptr); }
char *__XtMalloc (unsigned size) { return XtMalloc (size); }
char *__XtCalloc (unsigned num, unsigned size) { return XtCalloc (num, size); }

/* ---------- classes ---------- */
Boolean _XtCheckSubclassFlag (Widget object, _XtXtEnum flag)
{
  if (!object) return False;
  unsigned k = R (object)->klass->kind;
  switch (flag) {
  case 0x02: return (k & K_RECT) != 0;
  case 0x04: return (k & K_WIDGET) != 0;
  case 0x08: return (k & K_COMPOSITE) != 0;
  case 0x10: return (k & K_CONSTRAINT) != 0;
  case 0x20: return (k & K_SHELL) != 0;
  case 0x40: return mq_is (object, wmShellWidgetClass);
  case 0x80: return mq_is (object, topLevelShellWidgetClass);
  default: return False;
  }
}

Boolean _XtIsSubclassOf (Widget object, WidgetClass widget_class, WidgetClass, _XtXtEnum) { return mq_is (object, widget_class); }
Boolean XtIsSubclass (Widget w, WidgetClass c) { return mq_is (w, c); }
Boolean XtIsObject (Widget w) { return w != nullptr; }
WidgetClass XtClass (Widget w) { return w ? R (w)->klass->xt : nullptr; }
WidgetClass XtSuperclass (Widget w) { return w ? w->core.widget_class->core_class.superclass : nullptr; }
Boolean XtIsManaged (Widget w) { return w && R (w)->managed; }
Boolean XtIsRealized (Widget w) { Widget s = mq_shell_of (w); return s && R (s)->realized; }
Boolean XtIsSensitive (Widget w)
{
  for (Widget x = w; x; x = R (x)->parent) if (!R (x)->sensitive) return False;
  return w != nullptr;
}

/* ---------- creation ---------- */
Widget XtCreateWidget (_Xconst char *name, WidgetClass klass, Widget parent, ArgList args, Cardinal n)
{
  return create_widget (name, klass, parent, args, n, (mq_class (klass)->kind & K_SHELL) != 0);
}

Widget XtCreateManagedWidget (_Xconst char *name, WidgetClass klass, Widget parent, ArgList args, Cardinal n)
{
  Widget w = XtCreateWidget (name, klass, parent, args, n);
  XtManageChild (w);
  return w;
}

Widget XtVaCreateWidget (_Xconst char *name, WidgetClass klass, Widget parent, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, parent);
  collect_va (&ap, c);
  va_end (ap);
  return create_widget (name, klass, parent, c.args.data (), c.args.size (), (mq_class (klass)->kind & K_SHELL) != 0, c.typed);
}

Widget XtVaCreateManagedWidget (_Xconst char *name, WidgetClass klass, Widget parent, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, parent);
  collect_va (&ap, c);
  va_end (ap);
  Widget w = create_widget (name, klass, parent, c.args.data (), c.args.size (), (mq_class (klass)->kind & K_SHELL) != 0, c.typed);
  XtManageChild (w);
  return w;
}

Widget XtCreatePopupShell (_Xconst char *name, WidgetClass klass, Widget parent, ArgList args, Cardinal n)
{
  return create_widget (name, klass, parent, args, n, true);
}

Widget XtVaCreatePopupShell (_Xconst char *name, WidgetClass klass, Widget parent, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, parent);
  collect_va (&ap, c);
  va_end (ap);
  return create_widget (name, klass, parent, c.args.data (), c.args.size (), true, c.typed);
}

Widget XtAppCreateShell (_Xconst char *name, _Xconst char *class_, WidgetClass klass, Display *, ArgList args, Cardinal n)
{
  (void) class_;
  return create_widget (name ? name : mq_app_name (), klass, nullptr, args, n, false);
}

Widget XtVaAppCreateShell (_Xconst char *name, _Xconst char *class_, WidgetClass klass, Display *dpy, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, dpy);
  (void) class_;
  collect_va (&ap, c);
  va_end (ap);
  return create_widget (name ? name : mq_app_name (), klass, nullptr, c.args.data (), c.args.size (), false, c.typed);
}

Widget XtCreateApplicationShell (_Xconst char *name, WidgetClass klass, ArgList args, Cardinal n)
{
  return create_widget (name ? name : mq_app_name (), klass, nullptr, args, n, false);
}

void XtDestroyWidget (Widget w)
{
  if (!w || R (w)->destroying) return;
  if (R (w)->managed && R (w)->parent && R (R (w)->parent)->klass->unplace) R (R (w)->parent)->klass->unplace (R (w)->parent, w);
  /* the parent's delete_child, as Xt calls it (Paned destroys the pane's grip) */
  if (Widget p = R (w)->parent)
    if (!R (w)->is_popup && !R (p)->destroying && R (p)->klass->foreign && (R (p)->klass->kind & K_COMPOSITE))
      if (XtWidgetProc dc = reinterpret_cast<CompositeWidgetClass> (p->core.widget_class)->composite_class.delete_child) dc (w);
  destroy_rec (w);
  if (R (w)->parent) {
    R (R (w)->parent)->children.removeAll (w);
    R (R (w)->parent)->popups.removeAll (w);
    /* composite.children without it at once, as Xt's delete_child leaves it */
    if (!R (R (w)->parent)->destroying) mq_sync_children (R (w)->parent);
    if (R (w)->managed) mq_relayout (R (w)->parent);
  }
  free_rec (w);
}

/* ---------- management ---------- */
void XtManageChild (Widget w)
{
  if (!w || R (w)->managed || R (w)->destroying) return;
  R (w)->managed = true;
  if (R (w)->klass->kind & (K_WIDGET | K_GADGET)) w->core.managed = True;   /* parents' layouts read it */
  Widget p = R (w)->parent;
  if (p && !R (w)->is_popup) {
    for (MqClass *k = R (p)->klass; k; k = k->superclass)
      if (k->place) { k->place (p, w); break; }
  }
  mq_sync_visible (w);
  if (p && R (p)->realized) R (w)->realized = true;
}

void XtManageChildren (WidgetList children, Cardinal n) { for (Cardinal i = 0; i < n; i++) XtManageChild (children[i]); }

void XtUnmanageChild (Widget w)
{
  if (!w || !R (w)->managed) return;
  R (w)->managed = false;
  if (R (w)->klass->kind & (K_WIDGET | K_GADGET)) w->core.managed = False;
  Widget p = R (w)->parent;
  if (p && !R (w)->is_popup)
    for (MqClass *k = R (p)->klass; k; k = k->superclass)
      if (k->unplace) { k->unplace (p, w); break; }
  mq_sync_visible (w);
}

void XtUnmanageChildren (WidgetList children, Cardinal n) { for (Cardinal i = 0; i < n; i++) XtUnmanageChild (children[i]); }

void XtChangeManagedSet (WidgetList unmanage, Cardinal nu, XtDoChangeProc, XtPointer, WidgetList manage, Cardinal nm)
{
  XtUnmanageChildren (unmanage, nu);
  XtManageChildren (manage, nm);
}

void XtSetMappedWhenManaged (Widget w, _XtBoolean mapped)
{
  XtVaSetValues (w, XmNmappedWhenManaged, (XtArgVal) (mapped ? True : False), NULL);
}


static void change_managed_rec (Widget w)
{
  for (Widget c : R (w)->children) change_managed_rec (c);
  if (R (w)->klass->foreign && !R (w)->realized) mq_foreign_change_managed (w);
}

static void realize_rec (Widget w)
{
  R (w)->realized = true;
  if (R (w)->klass->kind & K_WIDGET) {
    mq_window_for (w);
    mq_sync_core (w);
    if (R (w)->klass->foreign)
      if (XtRealizeProc realize = w->core.widget_class->core_class.realize) {
        XtValueMask mask = 0;
        XSetWindowAttributes attrs;
        memset (&attrs, 0, sizeof attrs);
        realize (w, &mask, &attrs);
      }
  }
  for (Widget c : R (w)->children) realize_rec (c);
  /* Athena's input method contexts, as its VendorShell realize makes them */
  if ((R (w)->klass->kind & K_SHELL) && is_vendor_shell (R (w)->klass) && _XawImRealize) _XawImRealize (w);
}

void XtRealizeWidget (Widget w)
{
  if (!w) return;
  change_managed_rec (w);
  realize_rec (w);
  if ((R (w)->klass->kind & K_SHELL) && !R (w)->is_popup) {
    QWidget *win = mq_qw (w);
    if (win && mq_getb (w, XmNmappedWhenManaged)) {
      size_to_content (win);
      shell_apply (w, QByteArray ());
      if (!mq_getb (w, XmNiconic) || !mq_find_res (w, XmNiconic)) win->show ();
      else win->showMinimized ();
      R (w)->popped_up = true;
    }
  }
}

void XtUnrealizeWidget (Widget w)
{
  if (!w) return;
  R (w)->realized = false;
  if (QWidget *qw = mq_qw (w)) if (R (w)->klass->kind & K_SHELL) qw->hide ();
}

void XtPopup (Widget shell, XtGrabKind grab)
{
  if (!shell) return;
  /* Athena's menus of plain entries run as Qt menus */
  if (mq_xaw_run_menu (shell, grab)) return;
  /* a popup shell is realized here, not with its parent's tree: lay out
   * its children first, as XtRealizeWidget does (Athena's SimpleMenu sizes
   * itself in change_managed) */
  if (!R (shell)->realized) change_managed_rec (shell);
  realize_rec (shell);
  if (QWidget *win = mq_qw (shell)) {
    /* a menu that draws itself, popped up with a grab: a Qt popup, which
     * gets the pointer as X's grab gives it (press on the menu button,
     * release on an entry) */
    if (win->property ("_mq_drawn_shell").toBool ()) {
      Qt::WindowFlags f = (grab == XtGrabNone ? Qt::ToolTip : Qt::Popup) | Qt::FramelessWindowHint;
      if (win->windowFlags () != f) win->setWindowFlags (f);
    } else win->setWindowModality (grab == XtGrabExclusive ? Qt::ApplicationModal : Qt::NonModal);
  }
  mq_popup_shell (shell, true);
}

void XtPopupSpringLoaded (Widget shell) { XtPopup (shell, XtGrabExclusive); }
void XtPopdown (Widget shell) { if (shell) mq_popup_shell (shell, false); }

void XtCallbackNone (Widget, XtPointer closure, XtPointer) { XtPopup ((Widget) closure, XtGrabNone); }
void XtCallbackNonexclusive (Widget, XtPointer closure, XtPointer) { XtPopup ((Widget) closure, XtGrabNonexclusive); }
void XtCallbackExclusive (Widget, XtPointer closure, XtPointer) { XtPopup ((Widget) closure, XtGrabExclusive); }
void XtCallbackPopdown (Widget, XtPointer closure, XtPointer)
{
  auto *rec = (XtPopdownID) closure;
  if (rec) XtPopdown (rec->shell_widget);
}

/* ---------- accessors ---------- */
String XtName (Widget w) { return w ? R (w)->name.data () : nullptr; }
Widget XtParent (Widget w) { return w ? R (w)->parent : nullptr; }
Display *XtDisplay (Widget) { return mq_display; }
Display *XtDisplayOfObject (Widget) { return mq_display; }
Screen *XtScreen (Widget) { return DefaultScreenOfDisplay (mq_display); }
Screen *XtScreenOfObject (Widget) { return DefaultScreenOfDisplay (mq_display); }
Window XtWindow (Widget w) { return mq_window_for (w); }
Window XtWindowOfObject (Widget w)
{
  while (w && !mq_qw (w)) w = R (w)->parent;
  return mq_window_for (w);
}
XtAppContext XtWidgetToApplicationContext (Widget) { mq_ensure_app (); return mq_app; }
XtAppContext XtDisplayToApplicationContext (Display *) { mq_ensure_app (); return mq_app; }

Widget XtWindowToWidget (Display *, Window win) { return mq_widget_for_window (win); }

static Widget name_lookup (Widget w, const QByteArray &part, bool any_depth)
{
  QList<Widget> kids = R (w)->children + R (w)->popups;
  for (Widget c : kids)
    if (R (c)->name == part || (part.startsWith ('X') && R (c)->klass->class_name == part)) return c;
  if (any_depth)
    for (Widget c : kids)
      if (Widget r = name_lookup (c, part, true)) return r;
  return nullptr;
}

Widget XtNameToWidget (Widget reference, _Xconst char *names)
{
  if (!reference || !names) return nullptr;
  Widget w = reference;
  QByteArray s (names);
  int i = 0;
  while (i < s.size () && w) {
    bool loose = false;
    while (i < s.size () && (s[i] == '.' || s[i] == '*')) { if (s[i] == '*') loose = true; i++; }
    int j = i;
    while (j < s.size () && s[j] != '.' && s[j] != '*') j++;
    QByteArray part = s.mid (i, j - i);
    if (part.isEmpty ()) break;
    w = name_lookup (w, part, loose);
    i = j;
  }
  return w;
}

void XtSetSensitive (Widget w, _XtBoolean sensitive)
{
  if (!w) return;
  R (w)->sensitive = sensitive;
  if (QWidget *qw = mq_qw (w)) qw->setEnabled (sensitive);
  else if (QAction *a = mq_action (w)) a->setEnabled (sensitive);
  XtArgVal v = sensitive ? True : False;
  if (const ResDef *d = mq_find_res (w, XmNsensitive)) mq_store (w, d, v);
}

void XtMoveWidget (Widget w, _XtPosition x, _XtPosition y)
{
  if (w && mq_foreign_configure (w, x, y, w->core.width, w->core.height, w->core.border_width)) return;
  XtVaSetValues (w, XmNx, (XtArgVal) x, XmNy, (XtArgVal) y, NULL);
  if (QWidget *qw = mq_qw (w)) qw->move (x, y);
}

void XtResizeWidget (Widget w, _XtDimension width, _XtDimension height, _XtDimension bw)
{
  if (w && mq_foreign_configure (w, w->core.x, w->core.y, width, height, bw)) return;
  XtVaSetValues (w, XmNwidth, (XtArgVal) width, XmNheight, (XtArgVal) height, NULL);
}

void XtConfigureWidget (Widget w, _XtPosition x, _XtPosition y, _XtDimension width, _XtDimension height, _XtDimension bw)
{
  if (w && mq_foreign_configure (w, x, y, width, height, bw)) return;
  XtMoveWidget (w, x, y);
  XtResizeWidget (w, width, height, bw);
}

void XtTranslateCoords (Widget w, _XtPosition x, _XtPosition y, Position *rx, Position *ry)
{
  QWidget *qw = mq_qw (w);
  QPoint p = qw ? qw->mapToGlobal (QPoint (x, y)) : QPoint (x, y);
  if (rx) *rx = p.x ();
  if (ry) *ry = p.y ();
}

XtGeometryResult XtQueryGeometry (Widget w, XtWidgetGeometry *intended, XtWidgetGeometry *preferred)
{
  XtGeometryResult fr;
  if (preferred) {
    preferred->request_mode = 0;
    preferred->x = w->core.x; preferred->y = w->core.y;
    preferred->width = w->core.width; preferred->height = w->core.height;
    preferred->border_width = w->core.border_width;
  }
  if (preferred && mq_foreign_query_geometry (w, intended, preferred, &fr)) return fr;
  QWidget *qw = mq_qw (w);
  if (preferred) {
    preferred->request_mode = CWWidth | CWHeight;
    QSize s = qw ? qw->sizeHint () : QSize ();
    preferred->width = s.width ();
    preferred->height = s.height ();
  }
  return XtGeometryYes;
}

XtGeometryResult XtMakeGeometryRequest (Widget w, XtWidgetGeometry *request, XtWidgetGeometry *reply)
{
  if (!w || !request) return XtGeometryNo;
  return mq_make_geometry_request (w, request, reply);
}

XtGeometryResult XtMakeResizeRequest (Widget w, _XtDimension width, _XtDimension height, Dimension *rw, Dimension *rh)
{
  XtWidgetGeometry req, reply;
  req.request_mode = CWWidth | CWHeight;
  req.width = width;
  req.height = height;
  memset (&reply, 0, sizeof reply);
  XtGeometryResult r = mq_make_geometry_request (w, &req, &reply);
  if (r == XtGeometryAlmost) {
    if (rw) *rw = (reply.request_mode & CWWidth) ? reply.width : width;
    if (rh) *rh = (reply.request_mode & CWHeight) ? reply.height : height;
  } else {
    if (rw) *rw = w->core.width;
    if (rh) *rh = w->core.height;
  }
  return r;
}

/* ---------- values ---------- */
static void write_out (const ResDef *d, XtArgVal dst, XtArgVal v)
{
  void *p = (void *) dst;
  if (!p) return;
  switch (d->size) {
  case 1: *(unsigned char *) p = (unsigned char) v; break;
  case 2: *(unsigned short *) p = (unsigned short) v; break;
  case 4: *(unsigned int *) p = (unsigned int) v; break;
  default: memcpy (p, &v, qMin ((size_t) d->size, sizeof (XtArgVal))); break;
  }
}

void XtGetValues (Widget w, ArgList args, Cardinal n)
{
  if (!w) return;
  for (Cardinal i = 0; i < n; i++) {
    const ResDef *d = mq_find_res (w, args[i].name);
    QByteArray name = args[i].name;
    XtArgVal v = 0;
    bool handled = false;
    for (MqClass *k = R (w)->klass; k && !handled; k = k->superclass)
      if (k->fetch) { handled = k->fetch (w, name, &v); break; }
    if (!handled) {
      if (name == XmNchildren) { R (w)->scratch.resize (sizeof (Widget) * (R (w)->children.size () + 1));
        auto *list = (Widget *) R (w)->scratch.data ();
        for (int c = 0; c < R (w)->children.size (); c++) list[c] = R (w)->children[c];
        v = (XtArgVal) list; handled = true; }
      else if (name == XmNnumChildren) { v = R (w)->children.size (); handled = true; }
      else if (!d) {
        if (mq_foreign_fetch (w, name.constData (), args[i].value)) continue;
        bool done = false;
        for (MqClass *k = R (w)->klass; k && !done; k = k->superclass)
          if (k->get_other) { done = k->get_other (w, name.constData (), args[i].value); break; }
        if (done) continue;
      }
      else if (name == XmNwidth || name == XmNheight || name == XmNx || name == XmNy) {
        if (QWidget *qw = mq_qw (w)) {
          QWidget *q = qw->isVisible () || !qw->isWindow () ? qw : qw;
          QSize sz = q->isVisible () ? q->size () : q->sizeHint ().expandedTo (q->minimumSize ());
          v = name == XmNwidth ? sz.width () : name == XmNheight ? sz.height () : name == XmNx ? q->x () : q->y ();
          if (!q->isVisible () && (name == XmNwidth || name == XmNheight) && mq_isset (w, name.constData ()))
            v = mq_get (w, name.constData ());
          handled = true;
        }
      }
    }
    if (!d) {
      if (handled && args[i].value) {
        if (name == XmNnumChildren) *(Cardinal *) args[i].value = (Cardinal) v;
        else *(XtArgVal *) args[i].value = v;
      }
      continue;
    }
    if (!handled) v = mq_get (w, args[i].name);
    if (!strcmp (d->rtype, XmRXmString) && v && !handled) v = (XtArgVal) XmStringCopy ((XmString) v);
    write_out (d, args[i].value, v);
  }
  mq_foreign_get_values_hook (w, args, n);
}

void XtSetValues (Widget w, ArgList args, Cardinal n)
{
  if (!w) return;
  apply_args (w, args, n, false);
}

void XtVaSetValues (Widget w, ...)
{
  if (!w) return;
  ArgCollection c;
  va_list ap;
  va_start (ap, w);
  collect_va (&ap, c);
  va_end (ap);
  QList<XtArgVal> to_free;
  resolve_typed (w, c, to_free);
  apply_args (w, c.args.data (), c.args.size (), false);
  for (XtArgVal v : to_free) XmStringFree ((XmString) v);
}

void XtVaGetValues (Widget w, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, w);
  collect_va (&ap, c);
  va_end (ap);
  XtGetValues (w, c.args.data (), c.args.size ());
}

XtVarArgsList XtVaCreateArgsList (XtPointer unused, ...)
{
  auto *list = new _XtVarArgsListRec;
  va_list ap;
  va_start (ap, unused);
  collect_va (&ap, list->c);
  va_end (ap);
  return (XtVarArgsList) list;
}

ArgList XtMergeArgLists (ArgList a1, Cardinal n1, ArgList a2, Cardinal n2)
{
  ArgList r = (ArgList) XtMalloc (sizeof (Arg) * (n1 + n2));
  memcpy (r, a1, sizeof (Arg) * n1);
  memcpy (r + n1, a2, sizeof (Arg) * n2);
  return r;
}

void XtGetResourceList (WidgetClass, XtResourceList *list, Cardinal *num) { if (list) *list = nullptr; if (num) *num = 0; }

/* ---------- callbacks ---------- */
void XtAddCallback (Widget w, _Xconst char *name, XtCallbackProc proc, XtPointer closure)
{
  if (w && proc) { R (w)->callbacks[name].append ({ proc, closure }); mq_foreign_callbacks_changed (w, name); }
}

void XtAddCallbacks (Widget w, _Xconst char *name, XtCallbackList list)
{
  for (; list && list->callback; list++) XtAddCallback (w, name, list->callback, list->closure);
}

void XtRemoveCallback (Widget w, _Xconst char *name, XtCallbackProc proc, XtPointer closure)
{
  if (!w) return;
  QList<XtCallbackRec> &l = R (w)->callbacks[name];
  for (int i = 0; i < l.size (); i++)
    if (l[i].callback == proc && l[i].closure == closure) { l.removeAt (i); mq_foreign_callbacks_changed (w, name); return; }
}

void XtRemoveCallbacks (Widget w, _Xconst char *name, XtCallbackList list)
{
  for (; list && list->callback; list++) XtRemoveCallback (w, name, list->callback, list->closure);
}

void XtRemoveAllCallbacks (Widget w, _Xconst char *name) { if (w) { R (w)->callbacks.remove (name); mq_foreign_callbacks_changed (w, name); } }
void XtCallCallbacks (Widget w, _Xconst char *name, XtPointer call_data) { mq_call (w, name, call_data); }

void XtCallCallbackList (Widget w, XtCallbackList list, XtPointer call_data)
{
  for (; list && list->callback; list++) list->callback (w, list->closure, call_data);
}

XtCallbackStatus XtHasCallbacks (Widget w, _Xconst char *name)
{
  if (!w || !mq_find_res (w, name)) return XtCallbackNoList;
  return mq_has_callbacks (w, name) ? XtCallbackHasSome : XtCallbackHasNone;
}

/* ---------- application start-up ---------- */
void XtToolkitInitialize (void) {}

XtAppContext XtCreateApplicationContext (void) { mq_ensure_app (); return mq_app; }
void XtDestroyApplicationContext (XtAppContext) { fflush (stdout); }
void XtAppSetFallbackResources (XtAppContext app, String *specs) { if (app) app->fallback = specs; }

static char *base_name (const char *argv0)
{
  const char *s = argv0 ? strrchr (argv0, '/') : nullptr;
  return const_cast<char *> (s ? s + 1 : argv0 ? argv0 : "motif");
}

Display *XtOpenDisplay (XtAppContext app, _Xconst char *, _Xconst char *name, _Xconst char *class_,
                        XrmOptionDescRec *options, Cardinal n, int *argc, char **argv)
{
  if (!display_available ()) return nullptr;
  mq_ensure_app (argc, argv);
  const char *app_name = name ? name : base_name (argc && *argc > 0 ? argv[0] : nullptr);
  for (int i = 1; argc && i + 1 < *argc; i++) if (!strcmp (argv[i], "-name")) app_name = argv[i + 1];
  mq_resources_init (app_name, class_, app ? app->fallback : nullptr);
  mq_parse_command_line (options, n, argc, argv);
  return mq_display;
}

void XtDisplayInitialize (XtAppContext app, Display *, _Xconst char *name, _Xconst char *class_,
                          XrmOptionDescRec *options, Cardinal n, int *argc, char **argv)
{
  XtOpenDisplay (app, nullptr, name, class_, options, n, argc, argv);
}

Widget XtOpenApplication (XtAppContext *app_return, _Xconst char *class_, XrmOptionDescList options, Cardinal n,
                          int *argc, String *argv, String *fallback, WidgetClass klass, ArgList args, Cardinal num_args)
{
  XtAppContext app = XtCreateApplicationContext ();
  app->fallback = fallback;
  if (!XtOpenDisplay (app, nullptr, nullptr, class_, options, n, argc, argv)) {
    const char *d = getenv ("DISPLAY");
    fprintf (stderr, "Error: Can't open display: %s\n", d ? d : "");
    exit (1);
  }
  if (app_return) *app_return = app;
  QVector<Arg> all;
  all.append ({ (char *) XtNargc, (XtArgVal) (argc ? *argc : 0) });
  all.append ({ (char *) XtNargv, (XtArgVal) argv });
  for (Cardinal i = 0; i < num_args; i++) all.append (args[i]);
  return create_widget (mq_app_name (), klass ? klass : applicationShellWidgetClass, nullptr, all.data (), all.size (), false);
}

Widget XtVaOpenApplication (XtAppContext *app_return, _Xconst char *class_, XrmOptionDescList options, Cardinal n,
                            int *argc, String *argv, String *fallback, WidgetClass klass, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, klass);
  collect_va (&ap, c);
  va_end (ap);
  return XtOpenApplication (app_return, class_, options, n, argc, argv, fallback, klass, c.args.data (), c.args.size ());
}

Widget XtAppInitialize (XtAppContext *app_return, _Xconst char *class_, XrmOptionDescList options, Cardinal n,
                        int *argc, String *argv, String *fallback, ArgList args, Cardinal num_args)
{
  return XtOpenApplication (app_return, class_, options, n, argc, argv, fallback, applicationShellWidgetClass, args, num_args);
}

Widget XtVaAppInitialize (XtAppContext *app_return, _Xconst char *class_, XrmOptionDescList options, Cardinal n,
                          int *argc, String *argv, String *fallback, ...)
{
  ArgCollection c;
  va_list ap;
  va_start (ap, fallback);
  collect_va (&ap, c);
  va_end (ap);
  return XtOpenApplication (app_return, class_, options, n, argc, argv, fallback, applicationShellWidgetClass,
                            c.args.data (), c.args.size ());
}

Widget XtInitialize (_Xconst char *, _Xconst char *class_, XrmOptionDescRec *options, Cardinal n, int *argc, String *argv)
{
  return XtAppInitialize (nullptr, class_, options, n, argc, argv, nullptr, nullptr, 0);
}

XtLanguageProc XtSetLanguageProc (XtAppContext, XtLanguageProc, XtPointer) { return nullptr; }

/* ---------- errors and warnings ---------- */
static void default_error (String msg) { fprintf (stderr, "Error: %s\n", msg); exit (1); }
static void default_warning (String msg) { fprintf (stderr, "Warning: %s\n", msg); }

void XtAppError (XtAppContext app, _Xconst char *msg)
{
  if (app && app->error_handler) app->error_handler ((String) msg); else default_error ((String) msg);
  exit (1);   /* error handlers must not return */
}
void XtError (_Xconst char *msg) { XtAppError (mq_app, msg); }
void XtAppWarning (XtAppContext app, _Xconst char *msg)
{
  if (app && app->warning_handler) app->warning_handler ((String) msg); else default_warning ((String) msg);
}
void XtWarning (_Xconst char *msg) { XtAppWarning (mq_app, msg); }

static void format_msg (char *buf, size_t n, _Xconst char *def, String *params, Cardinal *num)
{
  const char *p[10] = {};
  for (Cardinal i = 0; num && i < *num && i < 10; i++) p[i] = params[i];
  snprintf (buf, n, def ? def : "", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9]);
}

void XtAppErrorMsg (XtAppContext app, _Xconst char *, _Xconst char *, _Xconst char *, _Xconst char *def, String *params, Cardinal *num)
{
  char buf[1024];
  format_msg (buf, sizeof buf, def, params, num);
  XtAppError (app, buf);
}
void XtErrorMsg (_Xconst char *a, _Xconst char *b, _Xconst char *c, _Xconst char *def, String *params, Cardinal *num)
{
  XtAppErrorMsg (mq_app, a, b, c, def, params, num);
}
void XtAppWarningMsg (XtAppContext app, _Xconst char *, _Xconst char *, _Xconst char *, _Xconst char *def, String *params, Cardinal *num)
{
  char buf[1024];
  format_msg (buf, sizeof buf, def, params, num);
  XtAppWarning (app, buf);
}
void XtWarningMsg (_Xconst char *a, _Xconst char *b, _Xconst char *c, _Xconst char *def, String *params, Cardinal *num)
{
  XtAppWarningMsg (mq_app, a, b, c, def, params, num);
}

XtErrorHandler XtAppSetErrorHandler (XtAppContext app, XtErrorHandler h _X_NORETURN)
{
  mq_ensure_app ();
  XtErrorHandler old = app->error_handler; app->error_handler = h; return old ? old : default_error;
}
XtErrorHandler XtAppSetWarningHandler (XtAppContext app, XtErrorHandler h)
{
  mq_ensure_app ();
  XtErrorHandler old = app->warning_handler; app->warning_handler = h; return old ? old : default_warning;
}
void XtSetErrorHandler (XtErrorHandler h _X_NORETURN) { mq_ensure_app (); mq_app->error_handler = h; }
void XtSetWarningHandler (XtErrorHandler h) { mq_ensure_app (); mq_app->warning_handler = h; }
XtErrorMsgHandler XtAppSetErrorMsgHandler (XtAppContext app, XtErrorMsgHandler h _X_NORETURN)
{
  XtErrorMsgHandler old = app->error_msg_handler; app->error_msg_handler = h; return old;
}
XtErrorMsgHandler XtAppSetWarningMsgHandler (XtAppContext app, XtErrorMsgHandler h)
{
  XtErrorMsgHandler old = app->warning_msg_handler; app->warning_msg_handler = h; return old;
}

void XtAppSetExitFlag (XtAppContext app) { if (app) app->exit_flag = true; QCoreApplication::exit (0); }
Boolean XtAppGetExitFlag (XtAppContext app) { return app && app->exit_flag; }

/* ---------- misc ---------- */
String XtResolvePathname (Display *, _Xconst char *, _Xconst char *filename, _Xconst char *, _Xconst char *, Substitution, Cardinal, XtFilePredicate)
{
  return filename && access (filename, R_OK) == 0 ? XtNewString ((char *) filename) : nullptr;
}

String XtFindFile (_Xconst char *path, Substitution, Cardinal, XtFilePredicate)
{
  return path && access (path, R_OK) == 0 ? XtNewString ((char *) path) : nullptr;
}

void XtSetTypeConverter (_Xconst char *from, _Xconst char *to, XtTypeConverter c, XtConvertArgList args, Cardinal n, XtCacheType, XtDestructor)
{
  mq_add_converter (from, to, c, nullptr, args, n);
}
void XtAppSetTypeConverter (XtAppContext, _Xconst char *from, _Xconst char *to, XtTypeConverter c, XtConvertArgList args, Cardinal n, XtCacheType, XtDestructor)
{
  mq_add_converter (from, to, c, nullptr, args, n);
}
void XtAppAddConverter (XtAppContext, _Xconst char *from, _Xconst char *to, XtConverter c, XtConvertArgList args, Cardinal n)
{
  mq_add_converter (from, to, nullptr, c, args, n);
}
void XtAddConverter (_Xconst char *from, _Xconst char *to, XtConverter c, XtConvertArgList args, Cardinal n)
{
  mq_add_converter (from, to, nullptr, c, args, n);
}

Boolean XtConvertAndStore (Widget w, _Xconst char *from_type, XrmValue *from, _Xconst char *to_type, XrmValue *to)
{
  if (!from || !to) return False;
  if (mq_program_convert (w, from_type, from, to_type, to)) return True;
  if (strcmp (from_type, XtRString) && strcmp (from_type, XmRString)) return False;
  ResDef d { "", false, "", "", to_type, to->size ? to->size : (unsigned) sizeof (XtArgVal), XtRString, 0, nullptr };
  static XtArgVal result;
  if (!mq_convert (w, &d, (const char *) from->addr, &result)) return False;
  if (to->addr) memcpy (to->addr, &result, qMin ((size_t) to->size, sizeof (XtArgVal)));
  else { to->addr = (XPointer) &result; to->size = sizeof (result); }
  return True;
}

/* Xt's own helpers for widgets that keep resources outside their record
 * (libXaw's input method code): an argument value to and from storage */
void _XtCopyFromArg (XtArgVal src, char *dst, unsigned int size)
{
  if (size > sizeof (XtArgVal)) { memmove (dst, (char *) src, size); return; }
  union { long l; int i; short s; char c; XtArgVal v; } u;
  if (size == sizeof (long)) u.l = (long) src;
  else if (size == sizeof (int)) u.i = (int) src;
  else if (size == sizeof (short)) u.s = (short) src;
  else if (size == sizeof (char)) u.c = (char) src;
  else u.v = src;
  memmove (dst, &u, size);
}

void _XtCopyToArg (char *src, XtArgVal *dst, unsigned int size)
{
  if (!*dst) {
    /* no address: the value itself */
    if (size == sizeof (long)) *dst = (XtArgVal) *(long *) src;
    else if (size == sizeof (int)) *dst = (XtArgVal) *(int *) src;
    else if (size == sizeof (short)) *dst = (XtArgVal) *(short *) src;
    else if (size == sizeof (char)) *dst = (XtArgVal) *(char *) src;
    else memcpy (dst, src, qMin ((size_t) size, sizeof (XtArgVal)));
  } else memmove ((char *) *dst, src, size);
}

/* the extension record of a type in a class record's chain (at byte_offset:
 * core_class.extension, composite_class.extension ...), as libXt finds it */
XtPointer XtGetClassExtension (WidgetClass wc, Cardinal byte_offset, XrmQuark type, long version, Cardinal record_size)
{
  if (!wc) return nullptr;
  auto *ext = *(ObjectClassExtension *) ((char *) wc + byte_offset);
  for (; ext; ext = (ObjectClassExtension) ext->next_extension)
    if (ext->record_type == type && ext->version >= version && ext->record_size >= record_size) return ext;
  return nullptr;
}

/* the Xt 1 interface: the result stays in static storage */
void XtConvert (Widget w, _Xconst char *from_type, XrmValue *from, _Xconst char *to_type, XrmValue *to)
{
  to->addr = nullptr;
  to->size = 0;
  if (!XtConvertAndStore (w, from_type, from, to_type, to)) { to->addr = nullptr; to->size = 0; }
}

/* a copy of the class's action table, which the caller frees */
void XtGetActionList (WidgetClass wc, XtActionList *list, Cardinal *n)
{
  *list = nullptr;
  *n = 0;
  if (!wc || !wc->core_class.num_actions || !wc->core_class.actions) return;
  *n = wc->core_class.num_actions;
  *list = (XtActionList) XtMalloc (*n * sizeof (XtActionsRec));
  memcpy (*list, wc->core_class.actions, *n * sizeof (XtActionsRec));
}

void XmAddProtocolCallback (Widget shell, Atom, Atom protocol, XtCallbackProc cb, XtPointer closure)
{
  s_wm_protocols.append ({ shell, { protocol, { cb, closure } } });
}

void XmRemoveProtocolCallback (Widget shell, Atom, Atom protocol, XtCallbackProc cb, XtPointer closure)
{
  for (int i = 0; i < s_wm_protocols.size (); i++) {
    auto &p = s_wm_protocols[i];
    if (p.first == shell && p.second.first == protocol && p.second.second.callback == cb && p.second.second.closure == closure) {
      s_wm_protocols.removeAt (i);
      return;
    }
  }
}

void XmAddProtocols (Widget, Atom, Atom *, Cardinal) {}
void XmRemoveProtocols (Widget, Atom, Atom *, Cardinal) {}
void XmActivateProtocol (Widget, Atom, Atom) {}
void XmDeactivateProtocol (Widget, Atom, Atom) {}
void XmSetProtocolHooks (Widget, Atom, Atom, XtCallbackProc, XtPointer, XtCallbackProc, XtPointer) {}

} /* extern "C" */

/* Athena tooltips (src/xaw/xaw_tip.c): the widget's tip is its Qt tooltip */
extern "C" void mq_set_tooltip (Widget w, const char *text)
{
  if (QWidget *qw = w ? mq_qw (w) : nullptr) qw->setToolTip (mq_mb_decode (text));
}

/* ---------- Xt calls of the Athena widgets and Xmu ---------- */
extern "C" {
/* a class's realize method: the widget's window is its Qt widget's */
void XtCreateWindow (Widget w, unsigned int, Visual *, XtValueMask mask, XSetWindowAttributes *attrs)
{
  Window win = mq_window_for (w);
  if (!win || !attrs) return;
  if (mask & CWBackPixel) XSetWindowBackground (XtDisplay (w), win, attrs->background_pixel);
  if (mask & CWCursor) XDefineCursor (XtDisplay (w), win, attrs->cursor);
}

/* class initialization: ours are ready, a program's class gets its run now */
void XtInitializeWidgetClass (WidgetClass c) { if (c && !mq_class (c)) mq_foreign_class (c); }

void XtGetConstraintResourceList (WidgetClass c, XtResourceList *list, Cardinal *num)
{
  if (list) *list = nullptr;
  if (num) *num = 0;
  WidgetClass k = c;
  bool constraint = false;
  for (; k; k = k->core_class.superclass) if (k == constraintWidgetClass) { constraint = true; break; }
  if (!constraint) return;
  auto *cc = reinterpret_cast<ConstraintWidgetClass> (c);
  Cardinal n = cc->constraint_class.num_resources;
  if (!n || !cc->constraint_class.resources) return;
  auto *out = (XtResourceList) XtMalloc (n * sizeof (XtResource));
  memcpy (out, cc->constraint_class.resources, n * sizeof (XtResource));
  if (list) *list = out; else XtFree ((char *) out);
  if (num) *num = n;
}

Boolean XtCallConverter (Display *d, XtTypeConverter converter, XrmValuePtr args, Cardinal num_args,
                         XrmValuePtr from, XrmValuePtr to, XtCacheRef *cache_ref)
{
  if (cache_ref) *cache_ref = nullptr;
  if (!converter) return False;
  XtPointer closure = nullptr;
  return converter (d, args, &num_args, from, to, &closure);
}

Boolean XtCvtStringToFont (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  static Font f;
  f = XLoadFont (d, from && from->addr ? (const char *) from->addr : "fixed");
  if (!to) return False;
  if (to->addr) {
    if (to->size < sizeof (Font)) { to->size = sizeof (Font); return False; }
    *(Font *) to->addr = f;
  } else to->addr = (XPointer) &f;
  to->size = sizeof (Font);
  return True;
}

/* Xt's public converters (XtTypeConverter): widget code such as Xbae
 * calls them directly. The value goes where the caller points to->addr (the
 * call fails, giving the size needed, if it is too small) or into static
 * storage, as libXt does. String values come from the resource converter. */
} /* extern "C" */
static Boolean cvt_store (XrmValuePtr to, const void *value, unsigned size)
{
  static union { XtArgVal v; double d; char bytes[sizeof (double) > sizeof (XtArgVal) ? sizeof (double) : sizeof (XtArgVal)]; } store;
  if (!to) return False;
  if (to->addr) {
    if (to->size < size) { to->size = size; return False; }
    memcpy (to->addr, value, size);
  } else {
    memcpy (store.bytes, value, size);
    to->addr = (XPointer) store.bytes;
  }
  to->size = size;
  return True;
}
static Boolean cvt_string (Display *d, const char *to_type, unsigned size, XrmValuePtr from, XrmValuePtr to)
{
  if (!from || !from->addr) return False;
  ResDef def { "", false, "", "", to_type, size, XtRString, 0, nullptr };
  XtArgVal v = 0;
  bool was = mq_builtin_conversion;
  mq_builtin_conversion = true;
  bool ok = mq_convert (nullptr, &def, (const char *) from->addr, &v);
  mq_builtin_conversion = was;
  if (!ok) {
    XtDisplayStringConversionWarning (d, (const char *) from->addr, to_type);
    return False;
  }
  switch (size) {   /* the value in the type's own size */
  case sizeof (char): { char c = (char) v; return cvt_store (to, &c, size); }
  case sizeof (short): { short s = (short) v; return cvt_store (to, &s, size); }
  case sizeof (int): { int i = (int) v; return cvt_store (to, &i, size); }
  default: return cvt_store (to, &v, size);
  }
}
static Boolean cvt_number (Display *d, const char *to_type, XrmValuePtr from, long *out)
{
  if (!from || !from->addr) return False;
  char *end = nullptr;
  const char *s = (const char *) from->addr;
  long n = strtol (s, &end, 0);
  while (end && isspace ((unsigned char) *end)) end++;
  if (end == s || (end && *end)) { XtDisplayStringConversionWarning (d, s, to_type); return False; }
  *out = n;
  return True;
}
extern "C" {

Boolean XtCvtStringToPixel (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  return cvt_string (d, XtRPixel, sizeof (Pixel), from, to);
}
Boolean XtCvtStringToBool (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  return cvt_string (d, XtRBool, sizeof (Bool), from, to);
}
Boolean XtCvtStringToBoolean (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  return cvt_string (d, XtRBoolean, sizeof (Boolean), from, to);
}
Boolean XtCvtStringToFontStruct (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  return cvt_string (d, XtRFontStruct, sizeof (XFontStruct *), from, to);
}
Boolean XtCvtStringToFontSet (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  return cvt_string (d, XtRFontSet, sizeof (XFontSet), from, to);
}
Boolean XtCvtStringToFloat (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  if (!from || !from->addr) return False;
  char *end = nullptr;
  float f = strtof ((const char *) from->addr, &end);
  if (end == (const char *) from->addr) { XtDisplayStringConversionWarning (d, (const char *) from->addr, XtRFloat); return False; }
  return cvt_store (to, &f, sizeof f);
}
Boolean XtCvtStringToInt (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  long n;
  if (!cvt_number (d, XtRInt, from, &n)) return False;
  int i = (int) n;
  return cvt_store (to, &i, sizeof i);
}
Boolean XtCvtStringToShort (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  long n;
  if (!cvt_number (d, XtRShort, from, &n)) return False;
  short v = (short) n;
  return cvt_store (to, &v, sizeof v);
}
Boolean XtCvtStringToDimension (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  long n;
  if (!cvt_number (d, XtRDimension, from, &n) || n < 0) return False;
  Dimension v = (Dimension) n;
  return cvt_store (to, &v, sizeof v);
}
Boolean XtCvtStringToUnsignedChar (Display *d, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  long n;
  if (!cvt_number (d, XtRUnsignedChar, from, &n) || n < 0 || n > 255) return False;
  unsigned char v = (unsigned char) n;
  return cvt_store (to, &v, sizeof v);
}
Boolean XtCvtIntToPixel (Display *, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  if (!from || !from->addr) return False;
  Pixel p = (Pixel) *(int *) from->addr;
  return cvt_store (to, &p, sizeof p);
}
Boolean XtCvtIntToBoolean (Display *, XrmValuePtr, Cardinal *, XrmValuePtr from, XrmValuePtr to, XtPointer *)
{
  if (!from || !from->addr) return False;
  Boolean b = *(int *) from->addr != 0;
  return cvt_store (to, &b, sizeof b);
}

void XtStringConversionWarning (_Xconst char *from, _Xconst char *to_type)
{
  fprintf (stderr, "Warning: Cannot convert string \"%s\" to type %s\n", from ? from : "", to_type ? to_type : "");
}
}
