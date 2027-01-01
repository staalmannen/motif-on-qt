/* XView regression test: sliders and numeric fields' arrows are Qt's;
 * XView still tracks the mouse, steps, limits and notifies. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xview/xview.h>
#include <xview/panel.h>

static Frame frame;
static Panel_item level, count, gone_slider, gone_number, gauge, gone_gauge;
static char log_[1000];

static void note (const char *s, int v)
{
  sprintf (log_ + strlen (log_), "%s=%d ", s, v);
}
static void slid (Panel_item item, int value, Event *event)
{
  note ((char *) xv_get (item, XV_KEY_DATA, 1), value);
}
static void number (Panel_item item, Event *event)
{
  note ((char *) xv_get (item, XV_KEY_DATA, 1), (int) xv_get (item, PANEL_VALUE));
}
static void change (Panel_item item, Event *event)
{
  note ("Change", 1);
  xv_set (level, PANEL_VALUE, 50, NULL);
  xv_set (count, PANEL_VALUE, 1, NULL);
  xv_set (gone_slider, XV_SHOW, FALSE, NULL);
  xv_set (gauge, PANEL_VALUE, 90, NULL);
  xv_set (gone_gauge, XV_SHOW, FALSE, NULL);
  xv_destroy_safe (gone_gauge);
  xv_destroy_safe (gone_number);
}
static Notify_value finish (Notify_client c, int which)
{
  xv_destroy_safe (frame);
  return NOTIFY_DONE;
}

#define ACT(proc, name) PANEL_NOTIFY_PROC, proc, XV_KEY_DATA, 1, name

int main (int argc, char **argv)
{
  const char *expect = "Level=21 Level=20 Up=6 Ends=100 Ends=0 Count=9 Count=10 Count=9 "
                       "Change=1 Level=51 Count=0 ";
  struct itimerval t = { { 0, 0 }, { 8, 0 } };
  Panel panel;
  alarm (25);
  setenv ("MOTIFQT_SCRIPT",
          "wait 1000; shot xviewsliders.png; click Level: 1 190 5; wait 600; click Level: 1 2 5; wait 600;"
          " click Up: 1 6 3; wait 600; click Ends:max; wait 200; click Ends:min; wait 200;"
          " click Count:up; wait 200; click Count:up; wait 200; click Count:up; wait 200; click Count:down; wait 200;"
          " click Change; wait 300; click Gone:; click None:up; click Level: 1 190 5; wait 600;"
          " click Count:down; wait 200; click Count:down; wait 200; shot xviewsliders-2.png", 0);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "Sliders", NULL);
  panel = xv_create (frame, PANEL, NULL);
  level = xv_create (panel, PANEL_SLIDER, PANEL_LABEL_STRING, "Level:", ACT (slid, "Level"),
                     PANEL_VALUE, 20, PANEL_SLIDER_WIDTH, 200, NULL);
  xv_create (panel, PANEL_SLIDER, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Ends:", ACT (slid, "Ends"),
             PANEL_VALUE, 50, PANEL_SLIDER_END_BOXES, TRUE, PANEL_TICKS, 11, PANEL_SLIDER_WIDTH, 200,
             PANEL_MIN_TICK_STRING, "low", PANEL_MAX_TICK_STRING, "high", NULL);
  xv_create (panel, PANEL_SLIDER, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Off:", PANEL_VALUE, 70,
             PANEL_INACTIVE, TRUE, NULL);
  gone_slider = xv_create (panel, PANEL_SLIDER, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Gone:",
                           ACT (slid, "Gone"), PANEL_SLIDER_END_BOXES, TRUE, NULL);
  xv_create (panel, PANEL_SLIDER, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Up:", ACT (slid, "Up"),
             PANEL_DIRECTION, PANEL_VERTICAL, PANEL_MAX_VALUE, 10, PANEL_VALUE, 5, PANEL_TICKS, 6,
             PANEL_SLIDER_END_BOXES, TRUE, NULL);
  count = xv_create (panel, PANEL_NUMERIC_TEXT, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Count:",
                     ACT (number, "Count"), PANEL_MAX_VALUE, 10, PANEL_VALUE, 8,
                     PANEL_VALUE_DISPLAY_LENGTH, 5, NULL);
  gone_number = xv_create (panel, PANEL_NUMERIC_TEXT, PANEL_LABEL_STRING, "None:", ACT (number, "None"),
                           PANEL_VALUE_DISPLAY_LENGTH, 5, NULL);
  xv_create (panel, PANEL_BUTTON, PANEL_LABEL_STRING, "Change", PANEL_NOTIFY_PROC, change, NULL);
  gauge = xv_create (panel, PANEL_GAUGE, PANEL_NEXT_ROW, -1, PANEL_LABEL_STRING, "Gauge:", PANEL_VALUE, 25,
                     PANEL_TICKS, 5, PANEL_GAUGE_WIDTH, 120, NULL);
  xv_create (panel, PANEL_GAUGE, PANEL_LABEL_STRING, "Tall:", PANEL_DIRECTION, PANEL_VERTICAL, PANEL_VALUE, 75,
             PANEL_GAUGE_WIDTH, 50, NULL);
  gone_gauge = xv_create (panel, PANEL_GAUGE, PANEL_LABEL_STRING, "Gone:", PANEL_VALUE, 50, PANEL_GAUGE_WIDTH, 40, NULL);
  window_fit (panel);
  window_fit (frame);
  notify_set_itimer_func (frame, (Notify_func) finish, ITIMER_REAL, &t, NULL);
  xv_main_loop (frame);
  printf ("%s\n%s\n", log_, strcmp (log_, expect) ? "FAILED" : "ok");
  return !!strcmp (log_, expect);
}
