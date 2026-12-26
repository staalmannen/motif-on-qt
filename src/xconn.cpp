/* The X connection's file descriptor (ConnectionNumber).
 *
 * Programs with an event loop of their own (XForms, plain Xlib programs)
 * wait in select() or poll() on the connection until the server has an
 * event. Here the "server" is Qt, in the same thread: while the program
 * waits, Qt does not run. So the descriptor is a pipe, and when the program
 * finds the queue empty (XPending, XEventsQueued: it is about to wait) a
 * watcher thread starts to watch what Qt's own event loop would wait on.
 * When any of it becomes ready, or a Qt timer is due, the watcher writes
 * to the pipe: the program's select() returns, it asks for events again,
 * and Qt runs and turns what happened into X events.
 *
 * What Qt waits on comes from GLib's main context, which Qt's event loop
 * uses on Linux (looked up at run time: Qt has GLib loaded already, the
 * programs do not link it). With another event loop the watcher wakes the
 * program every 10 ms instead. */
#include "private.h"
#include <QAbstractEventDispatcher>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/syscall.h>

namespace {

int s_conn[2] = { -1, -1 };     /* the connection: the program reads [0] */
int s_cancel[2] = { -1, -1 };   /* stops a watch */
/* never destroyed: the watcher still waits on them when the program exits */
std::mutex &s_lock = *new std::mutex;
std::condition_variable &s_cv = *new std::condition_variable;
bool s_job = false;             /* a watch to start */
bool s_watching = false;        /* the watcher is in poll() */
std::vector<pollfd> s_fds;
int s_timeout = -1;

void make_pipe (int p[2])
{
  if (pipe2 (p, O_CLOEXEC | O_NONBLOCK) != 0) p[0] = p[1] = -1;
}

/* the system call: read() may be XView's notifier (xview_compat.c) */
void drain (int fd)
{
  char buf[256];
  while (fd >= 0 && syscall (SYS_read, fd, buf, sizeof buf) > 0) {}
}

void watcher ()
{
  std::unique_lock<std::mutex> l (s_lock);
  for (;;) {
    s_cv.wait (l, [] { return s_job; });
    s_job = false;
    /* a cancel meant for the previous watch, sent after its poll() had
     * already returned (s_watching is cleared only below): left in the
     * pipe, it would end this watch at once without waking the program,
     * which then sleeps in select() for good (FOX's dctest, now and then).
     * Cancels for this watch are sent only once s_watching is set again,
     * under the same lock */
    drain (s_cancel[0]);
    std::vector<pollfd> fds = s_fds;
    int timeout = s_timeout;
    s_watching = true;
    l.unlock ();
    fds.push_back ({ s_cancel[0], POLLIN, 0 });
    poll (fds.data (), fds.size (), timeout);
    bool cancelled = fds.back ().revents & POLLIN;
    if (cancelled) drain (s_cancel[0]);
    else mq_wake_connection ();
    l.lock ();
    s_watching = false;
  }
}

/* what Qt's event loop would wait on now, and for how long at most */
bool qt_wait_set (std::vector<pollfd> &fds, int &timeout)
{
  struct GPollFD_ { int fd; unsigned short events, revents; };   /* GPollFD on Unix */
  using ctx_default_t = void *(*) ();
  using ctx_acquire_t = int (*) (void *);
  using ctx_release_t = void (*) (void *);
  using ctx_prepare_t = int (*) (void *, int *);
  using ctx_query_t = int (*) (void *, int, int *, GPollFD_ *, int);
  static auto ctx_default = (ctx_default_t) dlsym (RTLD_DEFAULT, "g_main_context_default");
  static auto acquire = (ctx_acquire_t) dlsym (RTLD_DEFAULT, "g_main_context_acquire");
  static auto release = (ctx_release_t) dlsym (RTLD_DEFAULT, "g_main_context_release");
  static auto prepare = (ctx_prepare_t) dlsym (RTLD_DEFAULT, "g_main_context_prepare");
  static auto query = (ctx_query_t) dlsym (RTLD_DEFAULT, "g_main_context_query");
  if (!ctx_default || !acquire || !release || !prepare || !query) return false;
  QAbstractEventDispatcher *d = QAbstractEventDispatcher::instance ();
  if (!d || !d->inherits ("QEventDispatcherGlib")) return false;
  void *ctx = ctx_default ();
  if (!acquire (ctx)) return false;
  int priority = 0;
  prepare (ctx, &priority);
  GPollFD_ g[64];
  int n = query (ctx, priority, &timeout, g, 64);
  release (ctx);
  for (int i = 0; i < n && i < 64; i++) fds.push_back ({ g[i].fd, (short) g[i].events, 0 });
  return true;
}

}

extern "C" { int mq_qt_depth = 0; }

int mq_connection_fd ()
{
  if (s_conn[0] < 0) {
    make_pipe (s_conn);
    make_pipe (s_cancel);
  }
  return s_conn[0];
}

void mq_wake_connection ()
{
  if (s_conn[1] < 0) return;
  char c = 1;
  ssize_t r = write (s_conn[1], &c, 1);
  (void) r;
}

/* idle: the program is about to wait on the connection; otherwise it is
 * reading events, and Qt runs */
void mq_connection_idle (bool idle)
{
  if (s_conn[0] < 0) return;
  std::lock_guard<std::mutex> l (s_lock);
  if (!idle) {
    drain (s_conn[0]);
    s_job = false;
    if (s_watching) {
      char c = 1;
      ssize_t r = write (s_cancel[1], &c, 1);
      (void) r;
    }
    return;
  }
  /* the watcher starts with the first program that waits on the
   * connection (Xt programs never do) */
  static bool started = false;
  if (!started) {
    if (s_cancel[0] < 0) return;
    std::thread (watcher).detach ();
    started = true;
  }
  /* a new watch (after the one in progress, if any, ends) */
  s_fds.clear ();
  s_timeout = -1;
  if (!qt_wait_set (s_fds, s_timeout)) { s_fds.clear (); s_timeout = 10; }
  s_job = true;
  s_cv.notify_one ();
}
