/* Qt's popup menus for toolkits on our Xlib (include/mq_menus.h) */
#include "private.h"
#include <QMenu>
#include <QActionGroup>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QImage>
#include <QPixmap>
#include <QIcon>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "mq_menus.h"

extern "C" void mq_xwindows_exit_late ();

struct MqMenu {
  QPointer<QMenu> menu;
  QActionGroup *radio = nullptr;     /* the run of radio items being added */
  std::vector<MqMenu *> subs;
  std::vector<QAction *> actions;    /* the items, to find by id */
};

static void end_radio (MqMenu *m) { m->radio = nullptr; }

extern "C" MqMenu *mq_menu_new (void)
{
  MqMenu *m = new MqMenu;
  m->menu = new QMenu;
  return m;
}

static void free_tree (MqMenu *m, bool top)
{
  for (MqMenu *s : m->subs) free_tree (s, false);
  if (top) delete m->menu.data ();   /* submenus are its children */
  delete m;
}

extern "C" void mq_menu_free (MqMenu *menu) { if (menu) free_tree (menu, true); }

extern "C" void mq_menu_add_item (MqMenu *m, const char *label, const char *shortcut, int flags, int id)
{
  QString text = QString::fromUtf8 (label ? label : "");
  /* a tab and the shortcut: QMenu shows it in the shortcut column without
   * making it a Qt shortcut (the toolkit handles its own keys) */
  if (shortcut && *shortcut) text += '\t' + QString::fromUtf8 (shortcut);
  QAction *a = m->menu->addAction (text);
  a->setData (id);
  a->setEnabled (!(flags & MQ_MENU_DISABLED));
  if (flags & (MQ_MENU_CHECK | MQ_MENU_RADIO)) {
    a->setCheckable (true);
    a->setChecked (flags & MQ_MENU_CHECKED);
  }
  if (flags & MQ_MENU_RADIO) {
    if (!m->radio) m->radio = new QActionGroup (m->menu);
    m->radio->addAction (a);
  } else end_radio (m);
  if (flags & MQ_MENU_DEFAULT) { QFont f = a->font (); f.setBold (true); a->setFont (f); }
  m->actions.push_back (a);
}

static QAction *find_id (MqMenu *m, int id)
{
  for (QAction *a : m->actions) if (a->data ().toInt () == id) return a;
  for (MqMenu *s : m->subs) if (QAction *a = find_id (s, id)) return a;
  return nullptr;
}

extern "C" void mq_menu_set_icon (MqMenu *m, int id, const unsigned int *argb, int width, int height)
{
  QAction *a = find_id (m, id);
  if (!a || !argb || width <= 0 || height <= 0) return;
  QImage img ((const uchar *) argb, width, height, width * 4, QImage::Format_ARGB32);
  a->setIcon (QIcon (QPixmap::fromImage (img.copy ())));
}

extern "C" void mq_menu_add_separator (MqMenu *m) { end_radio (m); m->menu->addSeparator (); }

extern "C" void mq_menu_add_title (MqMenu *m, const char *title)
{
  end_radio (m);
  m->menu->addSection (QString::fromUtf8 (title ? title : ""));
}

extern "C" MqMenu *mq_menu_add_submenu (MqMenu *m, const char *label, int flags)
{
  end_radio (m);
  MqMenu *s = new MqMenu;
  s->menu = m->menu->addMenu (QString::fromUtf8 (label ? label : ""));
  s->menu->menuAction ()->setEnabled (!(flags & MQ_MENU_DISABLED));
  m->subs.push_back (s);
  return s;
}

namespace {
/* watches the open menus: the item chosen, a menu bar title the pointer
 * moves onto, Left and Right in the top menu */
class MenuRun : public QObject {
public:
  QMenu *top;
  const MqMenuZone *zones;
  int n_zones, current;
  int result = MQ_MENU_NONE;
  MenuRun (QMenu *t, const MqMenuZone *z, int n, int cur) : top (t), zones (z), n_zones (n), current (cur) {}
  void finish (int r) { result = r; top->close (); }
protected:
  bool eventFilter (QObject *o, QEvent *e) override
  {
    if (e->type () == QEvent::MouseMove && n_zones > 0) {
      QPoint g = static_cast<QMouseEvent *> (e)->globalPosition ().toPoint ();
      for (int i = 0; i < n_zones; i++)
        if (i != current && QRect (zones[i].x, zones[i].y, zones[i].width, zones[i].height).contains (g)) {
          finish (MQ_MENU_ZONE (i));
          return true;
        }
    } else if (e->type () == MQ_QKeyPress && o == top) {
      int k = static_cast<QKeyEvent *> (e)->key ();
      QAction *act = top->activeAction ();
      if (k == Qt::Key_Left) { finish (MQ_MENU_LEFT); return true; }
      if (k == Qt::Key_Right && !(act && act->menu () && act->isEnabled ())) { finish (MQ_MENU_RIGHT); return true; }
    }
    return false;
  }
};

void watch (MqMenu *m, MenuRun *run)
{
  m->menu->installEventFilter (run);
  for (QAction *a : m->actions)
    QObject::connect (a, &QAction::triggered, run, [run, a] () { run->finish (a->data ().toInt ()); });
  for (MqMenu *s : m->subs) watch (s, run);
}
}

extern "C" int mq_menu_popup (Display *, MqMenu *m, int x_root, int y_root, int min_width,
                              int at_id, const MqMenuZone *zones, int n_zones, int current_zone)
{
  if (!m || !m->menu) return MQ_MENU_NONE;
  mq_ensure_app ();
  QMenu *menu = m->menu;
  if (min_width > 0) menu->setMinimumWidth (min_width);
  MenuRun run (menu, zones, n_zones, current_zone);
  watch (m, &run);
  QAction *at = at_id >= 0 ? find_id (m, at_id) : nullptr;
  if (at && !m->actions.empty () && std::find (m->actions.begin (), m->actions.end (), at) == m->actions.end ()) at = nullptr;
  QPointer<QMenu> guard (menu);
  menu->exec (QPoint (x_root, y_root), at);
  mq_xwindows_exit_late ();
  return run.result;
}

extern "C" int mq_use_qt_menus (void)
{
  const char *e = getenv ("MOTIFQT_TOOLKIT_MENUS");
  return !(e && *e && strcmp (e, "0") != 0);
}
