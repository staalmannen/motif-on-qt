/* Included ahead of every XView source (CMakeLists.txt): headers glibc's
 * other headers bring along and musl's do not - sys/ioctl.h for the
 * terminal ioctls, fcntl.h for O_RDONLY, sys/param.h for MAXNAMLEN;
 * errno.h, so that sources declaring "extern int errno" get the C
 * library's thread-local one. */
#include <sys/ioctl.h>
#include <fcntl.h>
#include <sys/param.h>
#include <errno.h>
