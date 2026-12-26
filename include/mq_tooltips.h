/* Qt's tooltips for toolkits that run on motif-on-qt's Xlib (FOX, FLTK
 * ...), which draw their own tooltip windows otherwise. The toolkit keeps
 * its own timing (when to show, when to hide); these only show the text
 * with the desktop's tooltip look. A plain C interface, so a toolkit's
 * replacement source needs no Qt headers. */
#ifndef MQ_TOOLTIPS_H
#define MQ_TOOLTIPS_H

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shows text (UTF-8, newlines break lines) as a tooltip for the pointer at
 * x_root, y_root (screen coordinates), replacing one already shown. */
void mq_tooltip_show (Display *dpy, int x_root, int y_root, const char *text);
void mq_tooltip_hide (void);

/* The text of the tooltip shown now, or NULL (free it with free()); for
 * tests */
char *mq_tooltip_text (void);

/* Whether toolkits should use these tooltips: 1 unless the environment
 * asks for the toolkits' own (MOTIFQT_TOOLKIT_TOOLTIPS=1) */
int mq_use_qt_tooltips (void);

#ifdef __cplusplus
}
#endif

#endif
