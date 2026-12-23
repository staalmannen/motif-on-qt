/* What the genuine XView library expects of the system, where today's
 * systems differ (built into the XView archive only). */
#include <sys/resource.h>
#include <sys/select.h>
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
