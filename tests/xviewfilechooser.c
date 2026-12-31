#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xview/xview.h>
#include <xview/file_chsr.h>

/* XView's file chooser as Qt's file dialog
 * (src/xview_qt/libxview/file_chooser/file_chsr.c): Open calls the notify
 * proc with the path and name; a notify proc returning XV_ERROR shows the
 * dialog again; Save of an existing file asks (XView's notice, a Qt
 * message box) before calling the notify proc; FILE_CHOOSER_DIRECTORY
 * follows the chosen folder. */
static Frame frame;
static char opened[256], saved[256];
static int save_calls;
static int open_proc (File_chooser fc, char *path, char *file, Xv_opaque d)
{ snprintf (opened, sizeof opened, "%s|%s", path, file); return XV_OK; }
static int save_proc (File_chooser fc, char *path, struct stat *exists)
{
  save_calls++;
  if (strstr (path, "refuse")) return XV_ERROR;
  snprintf (saved, sizeof saved, "%s", path);
  return XV_OK;
}
static Notify_value go (Notify_client c, int w)
{
  File_chooser o = xv_create (frame, FILE_CHOOSER, FILE_CHOOSER_TYPE, FILE_CHOOSER_OPEN,
                              FILE_CHOOSER_DIRECTORY, "/tmp", FILE_CHOOSER_NOTIFY_FUNC, open_proc, NULL);
  xv_set (o, XV_SHOW, TRUE, NULL);
  File_chooser s = xv_create (frame, FILE_CHOOSER, FILE_CHOOSER_TYPE, FILE_CHOOSER_SAVEAS,
                              FILE_CHOOSER_DIRECTORY, "/tmp", FILE_CHOOSER_NOTIFY_FUNC, save_proc, NULL);
  xv_set (s, XV_SHOW, TRUE, NULL);
  char *dir = (char *) xv_get (o, FILE_CHOOSER_DIRECTORY);
  int ok = !strcmp (opened, "/tmp/xvfc/a.txt|a.txt") && !strcmp (saved, "/tmp/xvfc/b.txt")
           && save_calls == 2 && dir && !strcmp (dir, "/tmp/xvfc");
  printf ("opened %s  saved %s (%d calls)  dir %s\n", opened, saved, save_calls, dir ? dir : "-");
  printf (ok ? "ok\n" : "FAILED\n");
  fflush (stdout);
  exit (!ok);
  return NOTIFY_DONE;
}
int main (int argc, char **argv)
{
  system ("rm -rf /tmp/xvfc; mkdir -p /tmp/xvfc && echo a > /tmp/xvfc/a.txt && echo b > /tmp/xvfc/b.txt");
  setenv ("MOTIFQT_SCRIPT", "wait 1200; file /tmp/xvfc/a.txt; wait 800; file /tmp/xvfc/refuse.txt;"
          " wait 800; file /tmp/xvfc/b.txt; wait 800; dialog Overwrite Existing File", 0);
  alarm (25);   /* XView catches SIGTERM: stop a hung run */
  xv_init (XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
  frame = xv_create (XV_NULL, FRAME, FRAME_LABEL, "files", XV_WIDTH, 200, XV_HEIGHT, 100, NULL);
  static struct itimerval t = {{0,0},{0,600000}};
  notify_set_itimer_func ((Notify_client) &t, go, ITIMER_REAL, &t, NULL);
  xv_main_loop (frame);
  return 0;
}
