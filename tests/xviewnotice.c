#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/notice.h>

/* XView notices that wait for an answer are Qt message boxes
 * (src/xview_qt/libxview/notice/): notice_prompt returns the button's
 * value (Tab then Space presses the second), and a NOTICE_BLOCK_THREAD
 * notice sets NOTICE_STATUS and calls its event proc (Return presses the
 * default button, here a label with '&'). A notice that does not block
 * is a Qt message box that does not wait: the program goes on, and the
 * button (Tab, Space: the second) later sets NOTICE_STATUS, calls the event
 * proc and takes the notice down; one the program shows, hides and
 * destroys again leaves nothing behind. */
static Frame frame;
static int proc_value = -1;
static void event_proc (Xv_Notice n, int value, Event *e) { proc_value = value; }
static int ok_block, status2 = -1, proc2 = -1, went_on;
static Xv_Notice n2;
static void event_proc2 (Xv_Notice n, int value, Event *e) { proc2 = value; }
static Notify_value check (Notify_client c, int w)
{
  int shown = (int) xv_get (n2, XV_SHOW);
  Xv_Notice n3 = xv_create (frame, NOTICE, NOTICE_MESSAGE_STRINGS, "Gone soon", NULL,
                            NOTICE_BUTTON_YES, "OK", NOTICE_BLOCK_THREAD, FALSE, NULL);
  xv_set (n3, XV_SHOW, TRUE, NULL);
  xv_set (n3, XV_SHOW, FALSE, NULL);
  xv_set (n3, XV_SHOW, TRUE, NULL);
  xv_destroy (n3);
  xv_destroy (n2);
  int ok = ok_block && went_on && status2 == 4 && proc2 == 4 && !shown;
  printf ("no block: went on %d  status %d  event proc %d  shown %d\n", went_on, status2, proc2, shown);
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
static Notify_value ask (Notify_client c, int w)
{
  int r1 = notice_prompt (frame, NULL, NOTICE_MESSAGE_STRINGS, "Save changes?", "Second line", NULL,
                          NOTICE_BUTTON_YES, "Save", NOTICE_BUTTON_NO, "Discard", NULL);
  int status = -1;
  Xv_Notice n = xv_create (frame, NOTICE, NOTICE_MESSAGE_STRINGS, "Pick one", NULL,
                           NOTICE_BUTTON, "A & B", 7, NOTICE_BUTTON, "Other", 8,
                           NOTICE_BLOCK_THREAD, TRUE, NOTICE_STATUS, &status, NOTICE_EVENT_PROC, event_proc, NULL);
  xv_set (n, XV_SHOW, TRUE, NULL);
  ok_block = r1 == NOTICE_NO && status == 7 && proc_value == 7;
  printf ("prompt %d (no %d)  status %d  event proc %d\n", r1, NOTICE_NO, status, proc_value);
  n2 = xv_create (frame, NOTICE, NOTICE_MESSAGE_STRINGS, "Not waiting", NULL,
                  NOTICE_BUTTON_YES, "Yes", NOTICE_BUTTON, "Four", 4,
                  NOTICE_BLOCK_THREAD, FALSE, NOTICE_STATUS, &status2, NOTICE_EVENT_PROC, event_proc2, NULL);
  xv_set (n2, XV_SHOW, TRUE, NULL);
  went_on = proc2 == -1;
  static struct itimerval t2 = {{0,0},{2,500000}};
  notify_set_itimer_func ((Notify_client) &t2, check, ITIMER_REAL, &t2, NULL);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  setenv ("MOTIFQT_SCRIPT", "wait 1200; key Tab; wait 100; key space; wait 800; key Return; wait 800; key Tab; wait 100; key space", 0);
  alarm (25);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "notices", XV_WIDTH, 200, XV_HEIGHT, 100, NULL);
  static struct itimerval t = {{0,0},{0,600000}};
  notify_set_itimer_func ((Notify_client) &t, ask, ITIMER_REAL, &t, NULL);
  xv_main_loop (frame);
  return 0;
}
