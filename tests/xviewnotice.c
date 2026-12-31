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
 * default button, here a label with '&'). */
static Frame frame;
static int proc_value = -1;
static void event_proc (Xv_Notice n, int value, Event *e) { proc_value = value; }
static Notify_value ask (Notify_client c, int w)
{
  int r1 = notice_prompt (frame, NULL, NOTICE_MESSAGE_STRINGS, "Save changes?", "Second line", NULL,
                          NOTICE_BUTTON_YES, "Save", NOTICE_BUTTON_NO, "Discard", NULL);
  int status = -1;
  Xv_Notice n = xv_create (frame, NOTICE, NOTICE_MESSAGE_STRINGS, "Pick one", NULL,
                           NOTICE_BUTTON, "A & B", 7, NOTICE_BUTTON, "Other", 8,
                           NOTICE_BLOCK_THREAD, TRUE, NOTICE_STATUS, &status, NOTICE_EVENT_PROC, event_proc, NULL);
  xv_set (n, XV_SHOW, TRUE, NULL);
  int ok = r1 == NOTICE_NO && status == 7 && proc_value == 7;
  printf ("prompt %d (no %d)  status %d  event proc %d\n", r1, NOTICE_NO, status, proc_value);
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  setenv ("MOTIFQT_SCRIPT", "wait 1200; key Tab; wait 100; key space; wait 800; key Return", 0);
  alarm (25);
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "notices", XV_WIDTH, 200, XV_HEIGHT, 100, NULL);
  static struct itimerval t = {{0,0},{0,600000}};
  notify_set_itimer_func ((Notify_client) &t, ask, ITIMER_REAL, &t, NULL);
  xv_main_loop (frame);
  return 0;
}
