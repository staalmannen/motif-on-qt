/* Qt's popup menus for toolkits that run on motif-on-qt's Xlib (FOX,
 * FLTK ...), which draw their own menus otherwise: the toolkit builds a
 * menu from its items, runs it, and gets back the item chosen. A plain C
 * interface, so a toolkit's replacement source needs no Qt headers. */
#ifndef MQ_MENUS_H
#define MQ_MENUS_H

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MqMenu MqMenu;

enum {
  MQ_MENU_DISABLED = 1,      /* greyed */
  MQ_MENU_CHECK = 2,         /* a check box item */
  MQ_MENU_RADIO = 4,         /* a radio item (one of the adjacent radio items) */
  MQ_MENU_CHECKED = 8,       /* the check or radio item is on */
  MQ_MENU_DEFAULT = 16       /* shown bold, the menu's default */
};

/* A new, empty menu; free it (and its submenus) with mq_menu_free. */
MqMenu *mq_menu_new (void);
void mq_menu_free (MqMenu *menu);

/* Items, in order. Labels are UTF-8 and may mark a mnemonic with '&';
 * shortcut is the text shown at the right ("Ctrl+S"), or NULL; id >= 0 is
 * what mq_menu_popup returns when the item is chosen. An icon is optional:
 * width x height pixels of 0xAARRGGBB, or NULL. */
void mq_menu_add_item (MqMenu *menu, const char *label, const char *shortcut,
                       int flags, int id);
void mq_menu_set_icon (MqMenu *menu, int id, const unsigned int *argb, int width, int height);
void mq_menu_add_separator (MqMenu *menu);
void mq_menu_add_title (MqMenu *menu, const char *title);
/* a submenu, filled through the menu returned (owned by menu) */
MqMenu *mq_menu_add_submenu (MqMenu *menu, const char *label, int flags);

/* Where a menu bar's titles are, in root (screen) coordinates, for
 * mq_menu_popup: moving the pointer onto another title closes the menu
 * with MQ_MENU_ZONE(i), so the toolkit can open that title's menu. */
typedef struct { int x, y, width, height; } MqMenuZone;

enum {
  MQ_MENU_NONE = -1,         /* closed without a choice */
  MQ_MENU_LEFT = -2,         /* Left pressed in the top menu: the previous title */
  MQ_MENU_RIGHT = -3         /* Right pressed there (not on a submenu): the next */
};
#define MQ_MENU_ZONE(i) (-100 - (i))
#define MQ_MENU_IS_ZONE(r) ((r) <= -100)
#define MQ_MENU_ZONE_INDEX(r) (-100 - (r))

/* Runs the menu (modal) at x_root, y_root, at least min_width wide; with
 * at_id >= 0 that item is put at the position instead of the menu's top
 * left (a choice button's current value). zones/current_zone: a menu
 * bar's titles (NULL, 0, -1 for none). Returns the id chosen or one of
 * the MQ_MENU_ results. */
int mq_menu_popup (Display *dpy, MqMenu *menu, int x_root, int y_root, int min_width,
                   int at_id, const MqMenuZone *zones, int n_zones, int current_zone);

/* Whether toolkits should use these menus: 1 unless the environment asks
 * for the toolkits' own (MOTIFQT_TOOLKIT_MENUS=1) */
int mq_use_qt_menus (void);

#ifdef __cplusplus
}
#endif

#endif
