/* What the genuine XView library expects of the system, where today's
 * systems differ (built into the XView archive only). */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

/* XView walks every descriptor up to getdtablesize() through fd_sets,
 * which hold FD_SETSIZE: with a raised limit (20000, a million in
 * containers) it reads past them. 1993's systems never had more. */
int getdtablesize (void)
{
  struct rlimit r;
  long n = getrlimit (RLIMIT_NOFILE, &r) == 0 ? (long) r.rlim_cur : FD_SETSIZE;
  return (int) (n > FD_SETSIZE || n <= 0 ? FD_SETSIZE : n);
}

/* XView's notifier replaces read(), select() and fcntl(), as on SunOS: a
 * program's read() can wait in the notifier and dispatch events meanwhile
 * (notify_do_dispatch), and fcntl() tells it which descriptors are
 * non-blocking. They are built as mq_xv_notifier_read ... (CMakeLists.txt)
 * and these are the functions the program gets. The notifier is not
 * reentrant and knows one thread: other threads (Qt's, our connection
 * watcher), and the main thread while it runs Qt's event loop for Xlib,
 * get the system calls. */
extern int mq_qt_depth;   /* xconn.cpp */
int mq_xv_notifier_read ();
int mq_xv_notifier_select ();
int mq_xv_notifier_fcntl (int fd, int cmd, ...);

static int notifier_thread (void)
{
  return syscall (SYS_gettid) == getpid () && mq_qt_depth == 0;
}

/* the system's select, without the notifier (pselect is not replaced);
 * the timeout left is written back, as Linux's select does */
static int raw_select (int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
  struct timespec ts, *tp = NULL, start;
  if (tv) {
    ts.tv_sec = tv->tv_sec;
    ts.tv_nsec = tv->tv_usec * 1000;
    tp = &ts;
    clock_gettime (CLOCK_MONOTONIC, &start);
  }
  int rc = pselect (n, r, w, e, tp, NULL);
  if (tv) {
    struct timespec now;
    clock_gettime (CLOCK_MONOTONIC, &now);
    long long left = (long long) tv->tv_sec * 1000000 + tv->tv_usec
                     - ((long long) (now.tv_sec - start.tv_sec) * 1000000 + (now.tv_nsec - start.tv_nsec) / 1000);
    if (left < 0 || rc > 0) left = left < 0 ? 0 : left;
    tv->tv_sec = left / 1000000;
    tv->tv_usec = left % 1000000;
  }
  return rc;
}

ssize_t read (int fd, void *buf, size_t n)
{
  if (!notifier_thread () || n > 0x7fffffff) return syscall (SYS_read, fd, buf, n);
  return mq_xv_notifier_read (fd, buf, (int) n);
}

int select (int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
  if (!notifier_thread ()) return raw_select (n, r, w, e, tv);
  return mq_xv_notifier_select (n, r, w, e, tv);
}

/* XView takes fcntl's argument as an int: commands with a pointer
 * (F_SETLK ...) would lose half of it on 64-bit systems. It only follows
 * the flags (F_GETFL, F_SETFL: non-blocking and asynchronous I/O). */
int fcntl (int fd, int cmd, ...)
{
  va_list ap;
  va_start (ap, cmd);
  long arg = va_arg (ap, long);
  va_end (ap);
  if ((cmd == F_GETFL || cmd == F_SETFL) && notifier_thread ())
    return mq_xv_notifier_fcntl (fd, cmd, (int) arg);
  return syscall (SYS_fcntl, fd, cmd, arg);
}

/* The notifier's own system calls (notify/linux_select.c makes them with
 * glibc's __select, or with the _syscall macros of 1990s Linux, which
 * today's C libraries lack; that file is not built). */
int linux_select (int width, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
  struct timeval copy, *tp = NULL;   /* XView keeps its timeout as it was */
  if (tv) { copy = *tv; tp = &copy; }
  return raw_select (width, r, w, e, tp);
}

#ifndef __GLIBC__
int sys_fcntl (int fd, int cmd, int arg) { return syscall (SYS_fcntl, fd, cmd, (long) arg); }
int sys_read (int fd, char *buf, off_t n) { return syscall (SYS_read, fd, buf, (size_t) n); }

/* BSD calls XView's programs use that musl never had (textedit) */
#include <limits.h>
char *getwd (char *buf)
{
  if (getcwd (buf, PATH_MAX)) return buf;
  strcpy (buf, strerror (errno));   /* getwd's error: the message, in buf */
  return NULL;
}

int sigsetmask (int mask)
{
  sigset_t set, old;
  int i, r = 0;
  sigemptyset (&set);
  for (i = 1; i < 32; i++)
    if (mask & (1 << (i - 1))) sigaddset (&set, i);
  sigprocmask (SIG_SETMASK, &set, &old);
  for (i = 1; i < 32; i++)
    if (sigismember (&old, i)) r |= 1 << (i - 1);
  return r;
}
#endif

/* The test script (mq_script.cpp) finds a panel item by its label: the
 * window it is drawn in and where. */
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/canvas.h>
#include <string.h>
extern Xv_object win_data ();
extern int mq_xwindow_list (unsigned long *out, int max);   /* xlib.cpp */

int mq_xview_find (const char *label, unsigned long *window, int *x, int *y, int *w, int *h)
{
  unsigned long wins[512];
  int i, n = mq_xwindow_list (wins, 512);
  Display *dpy = xv_default_server ? (Display *) xv_get (xv_default_server, XV_DISPLAY) : NULL;
  if (!dpy) return 0;
  for (i = 0; i < n; i++) {
    Xv_object obj = win_data (dpy, (XID) wins[i]);
    Panel_item item;
    if (!obj || !xv_get (obj, XV_IS_SUBTYPE_OF, PANEL)) continue;
    PANEL_EACH_ITEM (obj, item)
      char *s = (char *) xv_get (item, PANEL_LABEL_STRING);
      Rect *r;
      Xv_window pw;
      if (!s || strcmp (s, label) || !xv_get (item, XV_SHOW)) continue;
      r = (Rect *) xv_get (item, PANEL_ITEM_RECT);
      pw = (Xv_window) xv_get (obj, CANVAS_NTH_PAINT_WINDOW, 0);
      *window = (unsigned long) xv_get (pw ? pw : obj, XV_XID);
      *x = r->r_left; *y = r->r_top; *w = r->r_width; *h = r->r_height;
      return 1;
    PANEL_END_EACH
  }
  return 0;
}

/* The BSD error message table XView's text editor reports file errors
 * with: gone from musl, and from glibc 2.32 for new programs. Filled from
 * strerror () at start-up. */
#include <stdlib.h>
#define MQ_NERR 160
int sys_nerr = MQ_NERR;
char *sys_errlist[MQ_NERR];

__attribute__ ((constructor)) static void fill_errlist (void)
{
  int i;
  for (i = 0; i < MQ_NERR; i++) sys_errlist[i] = strdup (strerror (i));
}
