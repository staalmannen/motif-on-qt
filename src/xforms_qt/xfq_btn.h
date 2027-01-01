/* Motif on Qt (ours) - XForms objects as Qt widgets (xfq_btn.c) */
#ifndef XFQ_BTN_H
#define XFQ_BTN_H

#include <mq_widgets.h>

/* the object's widget (MQ_BUTTON_*), made when needed; NULL: XForms paints */
MqButton *xfq_btn( FL_OBJECT * obj, int kind );
/* ... its look and place, where XForms would draw it */
void xfq_btn_show( FL_OBJECT * obj, MqButton * b, int flags, int x, int y, int w, int h );
void xfq_btn_label( FL_OBJECT * obj, MqButton * b );
void xfq_btn_forget( FL_OBJECT * obj );
int xfq_plain_label( FL_OBJECT * obj );     /* text Qt can show */
int xfq_mark( FL_OBJECT * obj, int kind );  /* check, radio, light buttons */

#endif
