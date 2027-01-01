/* Motif on Qt (ours) - XForms objects as Qt widgets (xfq_btn.c) */
#ifndef XFQ_BTN_H
#define XFQ_BTN_H

#include <mq_widgets.h>

/* the object's widget (MQ_BUTTON_*), made when needed; NULL: XForms paints */
MqButton *xfq_btn( FL_OBJECT * obj, int kind );
/* ... one of several (part 0, 1, ...) of an object like a counter */
MqButton *xfq_btn_part( FL_OBJECT * obj, int part, int kind );
/* ... its look and place, where XForms would draw it */
void xfq_btn_show( FL_OBJECT * obj, MqButton * b, int flags, int x, int y, int w, int h );
void xfq_btn_label( FL_OBJECT * obj, MqButton * b );
void xfq_btn_forget( FL_OBJECT * obj );
int xfq_plain_label( FL_OBJECT * obj );     /* text Qt can show */
void xfq_btn_font( FL_OBJECT * obj, MqButton * b, int style, int size );
/* the arrow button for a symbol label ("@8>", "@<<" ...), or -1 */
int xfq_arrow_label( const char * label );
/* an object that is a field showing text, part as above; 0: not done */
int xfq_field( FL_OBJECT * obj, int part, int x, int y, int w, int h, const char * text );
/* a scroll bar object (scrollbar.c); 0: painted */
int xfq_scrollbar( FL_OBJECT * obj );
/* an entry picked in a popup (popup.c): what fl_popup_do() does then */
FL_POPUP_RETURN *xfq_popup_chosen( FL_POPUP_ENTRY * e );
int xfq_mark( FL_OBJECT * obj, int kind );  /* check, radio, light buttons */

#endif
